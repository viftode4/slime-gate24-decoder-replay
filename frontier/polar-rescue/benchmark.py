"""Calibrate a polar rescue gate, then open fresh paired streams."""
import argparse
import hashlib
import itertools
import json
import math
from pathlib import Path
import secrets
import sys

sys.path.insert(0, str(Path(__file__).parent / "bp-osd" / "stronger"))
from evaluate import p95, run
from polar_dev import polar_code
from crc_fixture import crc_code

ARMS = ("projected", "scl2", "scl4", "rescue")
LIMITS = (255_000, 440_000, 440_000, 440_000)
DEV = (573719, 730123, 890387, 938269)


def panels(binary, code, frozen_rows, seeds, frames, gate, extra):
    for seed in seeds:
        for index, snr in enumerate((1.0, 2.0)):
            yield run(binary, code, (seed << 8) | index, snr, frames, 500_000,
                      False, frontier=(*LIMITS, frozen_rows, gate, extra))


def write(path, data):
    with path.open("x") as out:
        json.dump(data, out, indent=2)
        out.write("\n")


def calibrate(binary, code, frozen_rows):
    results = []
    for gate, extra in itertools.product((14, 24, 32, 40, 56), (8_000, 16_000, 24_000, 40_000, 60_000)):
        candidate = baseline = errors = 0
        for summary, _, _ in panels(binary, code, frozen_rows, DEV, 256, gate, extra):
            arms = summary["metrics"]
            candidate += arms["rescue"]["cpu_ns"]
            baseline += arms["scl4"]["cpu_ns"]
            errors += arms["rescue"]["frame_error"]
        results.append(dict(gate=gate, extra=extra, candidate_cpu=candidate, baseline_cpu=baseline,
                            frame_errors=errors, ratio=candidate / baseline))
    choices = {}
    for name, target in (("matched", 0.96), ("upper", 1.14)):
        feasible = [row for row in results if row["ratio"] <= target]
        choices[name] = min(feasible or results,
                            key=(lambda row: (row["frame_errors"], row["ratio"]))
                            if feasible else (lambda row: row["ratio"]))
    return dict(grid=results, choices=choices)


def aggregate(samples):
    results = {}
    pairs = {}
    for arm, rows in samples.items():
        times = [r["cpu_ns"] for r in rows]
        results[arm] = {key: sum(row[key] for row in rows) for key in rows[0]}
        results[arm].update(frames=len(rows), p95_cpu_ns=p95(times), max_cpu_ns=max(times),
                            over_budget=sum(value > 500_000 for value in times))
        if arm != "rescue":
            comparisons = list(zip(samples["rescue"], rows, strict=True))
            wins = sum(a["frame_error"] < b["frame_error"] for a, b in comparisons)
            losses = sum(a["frame_error"] > b["frame_error"] for a, b in comparisons)
            total = wins + losses
            p = min(1.0, 2 * sum(math.comb(total, i) for i in range(min(wins, losses) + 1))
                    / (1 << total))
            pairs[arm] = dict(candidate_only=wins, baseline_only=losses, p=p)
    return dict(results=results, paired=pairs)


def evaluate(binary, code, frozen_rows, seeds, choices):
    results = {}
    for label, choice in {**choices, "full_rescue": dict(gate=0, extra=200_000)}.items():
        samples = {arm: [] for arm in ARMS}
        by_snr = {snr: {arm: [] for arm in ARMS} for snr in (1.0, 2.0)}
        digests = []
        for summary, _, metrics in panels(binary, code, frozen_rows, seeds, 1024,
                                           choice["gate"], choice["extra"]):
            digests.append(summary["observation_sha256"])
            for arm in ARMS:
                samples[arm].extend(metrics[arm])
                by_snr[summary["snr_db"]][arm].extend(metrics[arm])
        if len(set(digests)) != 8 or (results and digests != next(iter(results.values()))["digests"]):
            raise ValueError("holdout observation digests differ across panels")
        results[label] = dict(gate=choice["gate"], extra=choice["extra"], digests=digests,
                              aggregate=aggregate(samples),
                              by_snr={snr: aggregate(rows) for snr, rows in by_snr.items()})
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    binary, output = args.binary.resolve(), args.output
    output.mkdir()
    fixtures = {"mother": (polar_code(), 64), "crc11": crc_code()}
    calibrations = {name: calibrate(binary, code, frozen)
                    for name, (code, frozen) in fixtures.items()}
    for name, result in calibrations.items():
        write(output / f"{name}-calibration.json", result)
    sources = (Path("SHA256SUMS"), binary, *(output / f"{name}-calibration.json" for name in fixtures))
    write(output / "freeze.json", {str(path): hashlib.sha256(path.read_bytes()).hexdigest() for path in sources})
    seeds = {name: [secrets.randbits(96) for _ in range(4)] for name in fixtures}
    write(output / "seeds.json", seeds)
    for name, (code, frozen) in fixtures.items():
        result = evaluate(binary, code, frozen, seeds[name], calibrations[name]["choices"])
        write(output / f"{name}.json", result)


if __name__ == "__main__":
    main()
