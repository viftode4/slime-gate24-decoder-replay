"""Replay paired polar frames and a small exhaustive SCL control."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).parent / "bp-osd" / "stronger"))
from evaluate import p95, run
from polar_dev import polar_code

ARMS = ("projected", "sc", "scl2", "scl4", "scl8", "scl16", "scl32")
LIMITS = (255_000,) + (440_000,) * 6


def aggregate(samples):
    results = {}
    paired = {}
    for arm, rows in samples.items():
        times = [r["cpu_ns"] for r in rows]
        results[arm] = {key: sum(row[key] for row in rows) for key in rows[0]}
        results[arm].update(frames=len(rows), p95_cpu_ns=p95(times), max_cpu_ns=max(times),
                            over_budget=sum(value > 500_000 for value in times))
        if arm != "projected":
            pairs = list(zip(samples["projected"], rows, strict=True))
            wins = sum(a["frame_error"] < b["frame_error"] for a, b in pairs)
            losses = sum(a["frame_error"] > b["frame_error"] for a, b in pairs)
            total = wins + losses
            p = min(1.0, 2 * sum(math.comb(total, i) for i in range(min(wins, losses) + 1))
                    / (1 << total))
            paired[arm] = dict(candidate_only=wins, baseline_only=losses, p=p)
    return dict(results=results, paired=paired)


def exact_control(binary):
    n = 8
    for information in ((3, 5, 6, 7), (0, 3, 4, 7), (4, 5, 6, 7)):
        checks = [sum(1 << x for x in range(n) if x & i == i)
                  for i in range(n) if i not in information]
        generator = [sum(1 << x for x in range(n) if x & i == x) for i in information]
        code = n, checks, generator, 0
        for snr in (0.0, 2.0):
            run(binary, code, 27531, snr, 128, 500_000, True, frontier=LIMITS)
    return 768


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("seeds", type=Path)
    parser.add_argument("original_digests", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    binary = args.binary.resolve()
    checked = exact_control(binary)
    seeds = json.loads(args.seeds.read_text())
    expected = json.loads(args.original_digests.read_text())
    code = polar_code()
    samples = {arm: [] for arm in ARMS}
    by_snr = {snr: {arm: [] for arm in ARMS} for snr in (1.0, 2.0)}
    digests = []
    for seed in seeds:
        for i, snr in enumerate(by_snr):
            summary, _, metrics = run(binary, code, (seed << 8) | i, snr, 256,
                                      500_000, False, frontier=LIMITS)
            digests.append(summary["observation_sha256"])
            for arm in ARMS:
                samples[arm].extend(metrics[arm])
                by_snr[snr][arm].extend(metrics[arm])
    if len(set(digests)) != 8 or digests != expected:
        raise ValueError("the regenerated polar observations differ from the original panel")
    with args.output.open("x") as out:
        json.dump(dict(exact_control_frames=checked, limits=LIMITS, observation_sha256=digests,
                       manifest_sha256=hashlib.sha256(Path("SHA256SUMS").read_bytes()).hexdigest(),
                       aggregate=aggregate(samples),
                       by_snr={snr: aggregate(rows) for snr, rows in by_snr.items()}), out, indent=2)
        out.write("\n")


if __name__ == "__main__":
    main()
