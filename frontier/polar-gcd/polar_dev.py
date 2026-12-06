#!/usr/bin/env python3
"""Replay the NR polar (128,64) mother-code development panel."""
import argparse
import importlib.util
import json
from pathlib import Path

from evaluate import basis, run


# TS 38.212 Table 5.3.1.2-1, restricted to indices < 128, most reliable 64.
INFORMATION = (
    43, 98, 88, 30, 71, 45, 100, 51, 46, 75, 104, 53, 77, 54, 83, 57,
    112, 78, 85, 58, 99, 86, 60, 89, 101, 31, 90, 102, 105, 92, 47, 106,
    55, 113, 79, 108, 59, 114, 87, 116, 61, 91, 120, 62, 103, 93, 107, 94,
    109, 115, 110, 117, 118, 121, 122, 63, 124, 95, 111, 119, 123, 125,
    126, 127,
)


def polar_code():
    n = 128
    # F^⊗7 is its own inverse. A frozen coordinate is therefore a
    # column of F^⊗7, interpreted as a parity check on the encoded word.
    frozen = sorted(set(range(n)) - set(INFORMATION))
    checks = [sum(1 << x for x in range(n) if x & i == i) for i in frozen]
    standard_rows = [sum(1 << x for x in range(n) if x & i == x) for i in INFORMATION]
    assert len(set(INFORMATION)) == len(checks) == 64
    assert all(not ((check & row).bit_count() & 1)
               for check in checks for row in standard_rows)
    columns = [sum(1 << j for j, check in enumerate(checks) if check & (1 << x))
               for x in range(n)]
    pivots, generator = basis(columns, range(n))
    assert len(pivots) == len(generator) == 64
    info_mask = sum(1 << (row.bit_length() - 1) for row in generator)
    assert all((row & info_mask).bit_count() == 1 for row in generator)
    return n, checks, generator, info_mask


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--original', action='store_true', help='use the frozen three-arm runner')
    mode.add_argument('--fast', action='store_true')
    mode.add_argument('--gated', action='store_true')
    parser.add_argument('--budget-ns', type=int, default=500_000)
    parser.add_argument('--raw', type=Path, required=True)
    args = parser.parse_args()
    evaluate = run
    if args.original:
        path = Path(__file__).resolve().parents[1] / 'evaluate.py'
        spec = importlib.util.spec_from_file_location('frozen_evaluate', path)
        frozen = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(frozen)
        evaluate = frozen.run
    options = {'gated': True} if args.gated else {'fast': True} if args.fast else {}
    code = polar_code()
    with args.raw.open('x') as raw:
        for seed in range(3812801, 3812805):
            for i, snr in enumerate((1.0, 2.0)):
                summary, _, metrics = evaluate(args.binary.resolve(), code, (seed << 8) | i,
                                               snr, 128, args.budget_ns, False, **options)
                summary.update(case=str(seed), family='NR polar mother (128,64)')
                print(json.dumps(summary), flush=True)
                print(json.dumps({'summary': summary, 'per_frame': metrics}), file=raw, flush=True)


if __name__ == '__main__':
    main()
