#!/usr/bin/env python3
"""Run three paired decoders on development cases or evaluator-owned streams."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import math
import random
import subprocess

import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from replay import basis, bits, gallager, xor_images


SCALE = 65536


def development_codes(exact):
    n = 18 if exact else 126
    seeds = (19001, 19002) if exact else (91101, 91102, 91103, 91104)
    for seed in seeds:
        rows = gallager(n, seed)
        columns = [sum(1 << j for j, row in enumerate(rows) if row & (1 << i))
                   for i in range(n)]
        _, generator = basis(columns, range(n))
        information = sum(1 << (word.bit_length() - 1) for word in generator)
        yield str(seed), (n, rows, generator, information)


def systematic_code(path):
    data = json.loads(path.read_text())
    n, k = data['n'], data['k']
    rows = [int(x, 16) for x in data['checks']]
    generator = [int(x, 16) for x in data['generator']]
    information = (1 << k) - 1
    if n not in (127, 128) or k != 64 or len(rows) != n - k or len(generator) != k:
        raise ValueError('expected a (127,64) or (128,64) fixture')
    if any(row <= 0 or row >> n for row in rows):
        raise ValueError('invalid parity-check mask')
    columns = [sum(1 << j for j, row in enumerate(rows) if row & (1 << i))
               for i in range(n)]
    if len(basis(columns, range(n))[0]) != n - k:
        raise ValueError('parity-check matrix has the wrong rank')
    for i, word in enumerate(generator):
        if word >> n or word & information != 1 << i or any((row & word).bit_count() & 1 for row in rows):
            raise ValueError('fixture fails systematic generator or parity check')
    return n, rows, generator, information


def p95(values):
    return sorted(values)[math.ceil(0.95 * len(values)) - 1]


def run(binary, code, seed, snr, frames, budget, exact, fast=False, triples=False, interleaved=False, guided=False, bounded=False, adaptive=False, gated=False, frontier=None):
    n, rows, generator, information = code
    rng = random.Random(seed)
    sigma = (2 * len(generator) / n * 10 ** (snr / 10)) ** -0.5
    lines = [f'{n} {len(rows)} {frames} {budget} {information:x} {2 / (SCALE * sigma**2):.17g}',
             ' '.join(f'{row:x}' for row in rows)]
    objectives = []
    if exact:
        words = [0]
        for move in generator:
            words += [word ^ move for word in words]
    for _ in range(frames):
        sent = xor_images(rng.getrandbits(len(generator)), generator)
        llr = [round(SCALE * rng.gauss(-1 if sent & (1 << i) else 1, sigma)) for i in range(n)]
        lines.append(' '.join([f'{sent:x}', *map(str, llr)]))
        if exact:
            hard = sum((x < 0) << i for i, x in enumerate(llr))
            objectives.append(min(sum(abs(llr[i]) for i in bits(word ^ hard)) for word in words))
    arms = ('hybrid', 'mbp2', 'mbp3')
    argv = [binary]
    if frontier is not None:
        arms = ("projected", "scl2", "scl4", "rescue", "seeded", "crc4", "crc8", "crc16", "projected28", "projected40")
        argv.extend(map(str, frontier))
    elif gated:
        arms = ('gated_triples', 'bounded_osd2')
        argv.append('--gated')
    elif adaptive:
        arms = ('adaptive_triples', 'bounded_osd2')
        argv.append('--adaptive')
    elif bounded:
        arms = ('bounded_triples', 'bounded_osd2', 'dense_osd2')
        argv.append('--bounded')
    elif guided:
        arms = ('guided', 'fast_osd2', 'dense_osd2')
        argv.append('--guided')
    elif triples or interleaved:
        name = 'interleaved' if interleaved else 'triples'
        arms = (name, 'fast_osd2')
        argv.append(f'--{name}')
    elif fast:
        arms += ('fast_osd2',)
        argv.append('--fast')
    arm_count = len(arms)
    result = subprocess.run(argv, input='\n'.join(lines) + '\n', text=True,
                            stdout=subprocess.PIPE, check=True)
    records = list(csv.DictReader(result.stdout.splitlines()))
    if len(records) != arm_count * frames:
        raise ValueError('missing decoder outputs')
    metrics = {arm: [] for arm in arms}
    for i in range(frames):
        pair = records[arm_count*i:arm_count*(i+1)]
        if {row['arm'] for row in pair} != set(metrics):
            raise ValueError('unpaired decoder output')
        for row in pair:
            arm = row.pop('arm')
            reading = {key: int(value) for key, value in row.items()}
            if not reading['valid']:
                raise ValueError(f'{arm} returned an invalid word at frame {i}')
            if exact:
                if arm == 'crc16' and (not reading['certified'] or reading['objective'] != objectives[i]):
                    raise ValueError(f'{arm} failed full-list exhaustive control at frame {i}')
                if reading['objective'] < objectives[i]:
                    raise ValueError(f'{arm} returned an impossible objective')
                if ((arm == 'hybrid' and not reading['certified']) or
                        (arm in ('hybrid', 'gcd') and reading['certified'] and
                         reading['objective'] != objectives[i])):
                    raise ValueError(f'{arm} failed exact control at frame {i}')
            metrics[arm].append(reading)
    summary = {}
    for arm, readings in metrics.items():
        elapsed = [row['cpu_ns'] for row in readings]
        summary[arm] = {key: sum(row[key] for row in readings) for key in readings[0]}
        summary[arm].update(p95_cpu_ns=p95(elapsed), max_cpu_ns=max(elapsed),
                            over_budget=sum(value > budget for value in elapsed))
    selected = {}
    for comparator in arms[1:]:
        pairs = zip(metrics[arms[0]], metrics[comparator])
        candidate_only = comparator_only = 0
        for candidate, baseline in pairs:
            difference = baseline['frame_error'] - candidate['frame_error']
            candidate_only += difference == 1
            comparator_only += difference == -1
        selected[comparator] = dict(candidate_only_correct=candidate_only,
                                    comparator_only_correct=comparator_only)
    return dict(snr_db=snr, frames=frames, n=n, k=len(generator), budget_ns=budget,
                observation_sha256=hashlib.sha256('\n'.join(lines[2:]).encode()).hexdigest(),
                metrics=summary, discordant=selected), records, metrics


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    cases = parser.add_mutually_exclusive_group(required=True)
    cases.add_argument('--development', action='store_true')
    cases.add_argument('--exact', action='store_true')
    cases.add_argument('--matrix', type=Path)
    parser.add_argument('--streams', type=Path, help='evaluator-owned JSON list of integer seeds')
    parser.add_argument('--snr', type=float, nargs='+', default=[1.0, 2.0])
    parser.add_argument('--frames', type=int, default=128)
    parser.add_argument('--budget-ns', type=int, default=500_000)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--fast', action='store_true')
    mode.add_argument('--gated', action='store_true')
    parser.add_argument('--raw', type=Path)
    args = parser.parse_args()
    if args.matrix:
        if not args.streams:
            parser.error('--matrix requires --streams')
        streams = json.loads(args.streams.read_text())
        if len(streams) != 4 or len(set(streams)) != 4 or any(type(seed) is not int for seed in streams):
            parser.error('expected four distinct integer seeds')
        code = systematic_code(args.matrix)
        cases = [(f'stream-{i}', code, seed) for i, seed in enumerate(streams)]
    else:
        cases = [(label, code, 10 * int(label) + 1) for label, code in development_codes(args.exact)]
    output = args.raw.open('x') if args.raw else None
    try:
        for label, code, seed in cases:
            for i, snr in enumerate(args.snr):
                summary, _, metrics = run(args.binary.resolve(), code, (seed << 8) | i, snr,
                                          args.frames, args.budget_ns, args.exact, args.fast, gated=args.gated)
                summary.update(case=label, exhaustive=args.exact)
                print(json.dumps(summary), flush=True)
                if output:
                    print(json.dumps({'summary': summary, 'per_frame': metrics}), file=output, flush=True)
    finally:
        if output:
            output.close()


if __name__ == '__main__':
    main()
