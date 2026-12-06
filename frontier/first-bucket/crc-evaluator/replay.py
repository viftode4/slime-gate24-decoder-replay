"""Paired replay of the CRC-aided half-payload-rate UCI pilot."""

import argparse
import csv
import gzip
import hashlib
import itertools
import json
import math
from pathlib import Path
import random
import subprocess


HERE = Path(__file__).resolve().parent
ARMS = ("fast4", "fast8", "fallback4", "fallback8", "dynamic4", "dynamic8", "projected", "rescue")
FIELDS = ("valid", "frame_error", "payload_errors", "codeword_errors", "erasure",
          "list_incomplete", "base_erasure", "escalated", "improved")
SCALE = 256
CEILING_NS = 500000


def remainder(poly, divisor):
    while poly.bit_length() >= divisor.bit_length():
        poly ^= divisor << (poly.bit_length() - divisor.bit_length())
    return poly


def transform(word, n):
    for stride in (1 << k for k in range(n.bit_length() - 1)):
        for i in range(n):
            if not i & stride and word & (1 << (i + stride)):
                word ^= 1 << i
    return word


def inverse_row(i, n):
    return sum(1 << x for x in range(n) if x & i == i)


def image(bits, generators):
    out = 0
    while bits:
        at = bits & -bits
        out ^= generators[at.bit_length() - 1]
        bits ^= at
    return out


def transmit_order(n, e):
    """Return mother-code coordinates in transmitted order, TS 38.212 §5.4.1."""
    assert e == n
    subblock = (0, 1, 2, 4, 3, 5, 6, 7, 8, 16, 9, 17, 10, 18, 11, 19,
                12, 20, 13, 21, 14, 22, 15, 23, 24, 25, 26, 28, 27, 29, 30, 31)
    subblock_order = [subblock[(32 * i) // n] * (n // 32) + i % (n // 32)
                      for i in range(n)]
    t = next(i for i in range(1, e + 1) if i * (i + 1) // 2 >= e)
    addresses = [(i, j) for i in range(t) for j in range(t - i)][:e]
    triangle = dict(zip(addresses, subblock_order, strict=True))
    order = [triangle[i, j] for j in range(t) for i in range(t - j) if (i, j) in triangle]
    assert set(order) == set(range(n))
    return order


def fixture(cfg):
    a, n, e, k = (cfg[key] for key in ("A", "N", "E", "K"))
    assert (a, n, e, k) == (32, 64, 64, 43)
    order = json.loads((HERE / "reliability64.json").read_text())
    assert sorted(order) == list(range(n))
    enabled = sorted(order[-k:])
    divisor = int(cfg["crc_polynomial"], 16)
    checks = [inverse_row(i, n) for i in range(n) if i not in enabled]
    frozen = len(checks)
    words = []
    remainders = [remainder(1 << (k - 1 - i), divisor) for i in range(a)]
    for j in range(k - a):
        row = inverse_row(enabled[a + j], n)
        for i, rem in enumerate(remainders):
            if rem & (1 << (k - a - 1 - j)):
                row ^= inverse_row(enabled[i], n)
        checks.append(row)
    for i, rem in enumerate(remainders):
        before_crc = 1 << (k - 1 - i)
        with_crc = before_crc | rem
        assert remainder(with_crc, divisor) == 0
        u = sum(1 << p for j, p in enumerate(enabled) if with_crc & (1 << (k - 1 - j)))
        word = transform(u, n)
        assert transform(word, n) == u
        assert all((word & row).bit_count() % 2 == 0 for row in checks)
        words.append(word)
    payload = sum(1 << i for i in enabled[:a])
    assert len(set(transform(w, n) & payload for w in words)) == a
    return n, checks, frozen, payload, words, transmit_order(n, e)


def collect(binary, code, seed, snr, frames, exact=False):
    n, checks, frozen, payload, generator, order = code
    sigma = (2 * len(generator) / len(order) * 10 ** (snr / 10)) ** -0.5
    lines = [f"{n} {len(checks)} {frozen} {frames} {CEILING_NS} {payload:x} {2/(SCALE*sigma**2):.17g}",
             " ".join(f"{row:x}" for row in checks)]
    rng = random.Random(seed)
    observations = []
    objectives = []
    for _ in range(frames):
        sent = image(rng.getrandbits(len(generator)), generator)
        q = [0] * n
        for i in order:
            q[i] = round(SCALE * rng.gauss(-1 if sent & (1 << i) else 1, sigma))
        observation = " ".join(map(str, q))
        observations.append(observation)
        lines.append(f"{sent:x} {observation}")
        if exact:
            objectives.append(min(
                sum(abs(x) for i, x in enumerate(q) if bool(w & (1 << i)) != (x < 0))
                for w in (image(bits, generator) for bits in range(1 << len(generator)))))
    proc = subprocess.run([binary], input="\n".join(lines) + "\n", text=True,
                          capture_output=True, check=True)
    records = {arm: [] for arm in ARMS}
    for entry in csv.DictReader(proc.stdout.splitlines()):
        arm = entry.pop("arm")
        record = {field: int(value) for field, value in entry.items()}
        assert record["valid"] + record["erasure"] == 1
        assert not record["erasure"] or record["frame_error"] == 1
        records[arm].append(record)
    assert all(len(value) == frames for value in records.values())
    if exact:
        for arm in ("fast8", "fallback8", "dynamic4", "dynamic8"):
            assert [r["objective"] for r in records[arm]] == objectives
        assert not any(r["list_incomplete"] for rows in records.values() for r in rows)
    digest = hashlib.sha256("\n".join(lines[2:]).encode()).hexdigest()
    return digest, records, observations


def summary(samples):
    results = {}
    for arm, rows in samples.items():
        times = sorted(r["cpu_ns"] for r in rows)
        results[arm] = {field: sum(r[field] for r in rows) for field in FIELDS}
        results[arm].update(frames=len(rows), cpu_ns=sum(times), max_cpu_ns=times[-1],
                            p95_cpu_ns=times[math.ceil(0.95 * len(times)) - 1],
                            above_500us=sum(t > CEILING_NS for t in times))
    pairs = {}
    for challenger in ("rescue", "projected"):
        for control in ARMS:
            if control == challenger:
                continue
            wins = losses = 0
            for a, b in zip(samples[challenger], samples[control], strict=True):
                diff = b["frame_error"] - a["frame_error"]
                wins += diff == 1
                losses += diff == -1
            discordant = wins + losses
            p = min(1., 2 * sum(math.comb(discordant, j)
                                for j in range(min(wins, losses) + 1)) / (1 << discordant))
            pairs[f"{challenger}/{control}"] = dict(challenger_only=wins, control_only=losses, p=p)
    return dict(results=results, paired=pairs)


def controls(binary):
    n = 8
    enabled = (3, 5, 7)
    checks = [inverse_row(i, n) for i in range(n) if i not in enabled]
    frozen = len(checks)
    # This 2-bit payload appends one even-parity bit.
    checks.append(inverse_row(3, n) ^ inverse_row(5, n) ^ inverse_row(7, n))
    generator = [transform((1 << i) | (1 << 7), n) for i in enabled[:2]]
    code = n, checks, frozen, (1 << 3) | (1 << 5), generator, range(n)
    return [collect(binary, code, seed, snr, 128, True)[0]
            for seed, snr in itertools.product((8192, 48291), (0., 2.))]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("results", type=Path)
    parser.add_argument("raw", type=Path)
    args = parser.parse_args()
    binary = args.binary.resolve()
    protocol = json.loads((HERE / "protocol.json").read_text())
    assert tuple(protocol["arms"]) == ARMS
    code = fixture(protocol["fixture"])
    checks = controls(binary)
    print("512 exhaustive controls passed", flush=True)
    samples = {arm: [] for arm in ARMS}
    per_snr = {}
    batches = []
    seen = set()
    with gzip.open(args.raw, "xt", compresslevel=3) as raw:
        for snr_i, snr in enumerate(protocol["ebn0_db"]):
            panel = {arm: [] for arm in ARMS}
            for seed in protocol["seeds"]:
                seed = (seed << 8) | snr_i
                digest, records, observations = collect(binary, code, seed, snr, protocol["frames_per_seed"])
                for observed in observations:
                    assert observed not in seen
                    seen.add(observed)
                entry = dict(ebn0_db=snr, seed=seed, observation_sha256=digest)
                batches.append(entry)
                print(json.dumps(dict(batch=entry, samples=records)), file=raw)
                for arm, rows in records.items():
                    samples[arm].extend(rows)
                    panel[arm].extend(rows)
            per_snr[str(snr)] = summary(panel)
            print(snr, [(arm, row["frame_error"], row["cpu_ns"])
                       for arm, row in per_snr[str(snr)]["results"].items()], flush=True)
    assert len({batch["observation_sha256"] for batch in batches}) == len(batches)
    result = dict(protocol=protocol, controls=checks, batches=batches,
                  unique_observations=len(seen), aggregate=summary(samples), by_snr=per_snr)
    with args.results.open("x") as stream:
        json.dump(result, stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    main()
