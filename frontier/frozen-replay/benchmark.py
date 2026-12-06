"""Extend the frozen capped OSD-3 audit with aggregate-only receipts."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).parent / "bp-osd" / "stronger"))
from evaluate import development_codes, p95, run, systematic_code

ARMS = ("gated_triples", "bounded_osd2", "gcd", "orbgrand")
CEILING = 500_000
FULL = (CEILING, CEILING, 440_000, 440_000)
GRID = (10_000, 15_000, 20_000, 25_000, 30_000, 35_000, 40_000, 50_000, 65_000,
        85_000, 110_000, 150_000, 210_000, 300_000, 440_000)
DEVELOPMENT_SEEDS = (930239, 955397)
SNRS = (1.0, 2.0)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write(path, data):
    with path.open("x") as out:
        json.dump(data, out, indent=2)
        out.write("\n")


def batches(binary, code, seeds, frames, budgets, exact=False):
    for seed in seeds:
        for i, snr in enumerate(SNRS):
            yield run(binary, code, (seed << 8) | i, snr, frames,
                      CEILING, exact, frontier=budgets)


def calibration(binary, code):
    cpu = {}
    for cutoff in GRID:
        totals = dict.fromkeys(ARMS, 0)
        for summary, _, _ in batches(binary, code, DEVELOPMENT_SEEDS, 256,
                                     (CEILING, CEILING, cutoff, cutoff)):
            for arm in ARMS:
                totals[arm] += summary["metrics"][arm]["cpu_ns"]
        cpu[cutoff] = totals
    candidate_cost = sorted(row[ARMS[0]] for row in cpu.values())[len(cpu) // 2]

    def estimate(arm, target):
        for lo, hi in zip(GRID, GRID[1:]):
            low_cpu, high_cpu = cpu[lo][arm], cpu[hi][arm]
            if low_cpu <= target <= high_cpu and high_cpu > low_cpu:
                return round(lo + (hi - lo) * (target - low_cpu) / (high_cpu - low_cpu))
        return min(GRID, key=lambda cap: abs(cpu[cap][arm] - target))

    targets = {"matched": candidate_cost * 1.03, "upper": candidate_cost * 1.14}
    limits = {name: [CEILING, CEILING, *(estimate(arm, value) for arm in ARMS[2:])]
              for name, value in targets.items()}
    return dict(cpu=cpu, targets=targets, limits=limits)


def aggregate(samples):
    elapsed = {arm: [r["cpu_ns"] for r in samples[arm]] for arm in ARMS}
    results = {}
    for arm in ARMS:
        readings = samples[arm]
        times = elapsed[arm]
        results[arm] = {key: sum(row[key] for row in readings) for key in readings[0]}
        results[arm].update(frames=len(readings), p95_cpu_ns=p95(times), max_cpu_ns=max(times),
                            over_budget=sum(value > 500_000 for value in times))
    def paired(candidate):
        tests = {}
        for arm in ARMS:
            if arm == candidate:
                continue
            pairs = list(zip(samples[candidate], samples[arm], strict=True))
            wins = sum(a["frame_error"] < b["frame_error"] for a, b in pairs)
            losses = sum(a["frame_error"] > b["frame_error"] for a, b in pairs)
            discordant = wins + losses
            p = min(1.0, 2 * sum(math.comb(discordant, i) for i in range(min(wins, losses) + 1))
                    / (1 << discordant))
            tests[arm] = dict(candidate_only=wins, baseline_only=losses, p=p,
                              candidate_cpu_ratio=results[candidate]["cpu_ns"] / results[arm]["cpu_ns"])
        return tests

    candidates = ("gated_triples",)
    return dict(results=results, paired={candidate: paired(candidate) for candidate in candidates})



def original_digests(path):
    if path is None:
        return None
    with path.open() as stream:
        return [json.loads(row)["summary"]["observation_sha256"] for row in stream]


def holdout(binary, code, seeds, limits, original):
    results = {}
    for label, budget in (*limits.items(), ("full", FULL)):
        by_snr = {snr: {arm: [] for arm in ARMS} for snr in SNRS}
        samples = {arm: [] for arm in ARMS}
        digests = []
        for summary, _, metrics in batches(binary, code, seeds, 256, budget):
            digests.append(summary["observation_sha256"])
            for arm in ARMS:
                samples[arm].extend(metrics[arm])
                by_snr[summary["snr_db"]][arm].extend(metrics[arm])
        if original is not None and digests != original:
            raise ValueError("the regenerated observations differ from the original audit")
        if results and digests != next(iter(results.values()))["observation_sha256"]:
            raise ValueError("panels did not replay the same observations")
        results[label] = dict(budgets=budget, aggregate=aggregate(samples),
                              by_snr={snr: aggregate(rows) for snr, rows in by_snr.items()},
                              observation_sha256=digests)
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("matrix", type=Path)
    parser.add_argument("calibration", type=Path)
    parser.add_argument("--streams", type=Path)
    parser.add_argument("--original", type=Path, help="original 500 µs frames JSONL for hash validation")
    parser.add_argument("--output", type=Path, help="write only the aggregate receipt")
    args = parser.parse_args()
    binary, matrix_sha = args.binary.resolve(), sha(args.matrix)
    code = systematic_code(args.matrix)
    if args.streams is None:
        if args.original or args.output:
            parser.error("--original and --output require --streams")
        controls = [summary for _, small in development_codes(True)
                    for summary, _, _ in batches(binary, small, (408,), 64, FULL, exact=True)]
        write(args.calibration, dict(matrix_sha256=matrix_sha, binary_sha256=sha(binary),
                                     exhaustive=controls, **calibration(binary, code)))
        return

    if args.output is None:
        parser.error("--output is required with --streams")
    calibrated = json.loads(args.calibration.read_text())
    if calibrated["matrix_sha256"] != matrix_sha or calibrated["binary_sha256"] != sha(binary):
        raise ValueError("matrix or binary differs from calibration")
    seeds = json.loads(args.streams.read_text())
    if (len(seeds) != 4 or len(set(seeds)) != 4 or any(type(seed) is not int for seed in seeds)
            or set(seeds).intersection(DEVELOPMENT_SEEDS)):
        raise ValueError("expected four distinct evaluator seeds disjoint from calibration")
    original = original_digests(args.original)
    panels = holdout(binary, code, seeds, calibrated["limits"], original)
    write(args.output, dict(matrix_sha256=matrix_sha, streams_sha256=sha(args.streams),
                            calibration_sha256=sha(args.calibration),
                            original_observations_verified=original is not None, panels=panels))


if __name__ == "__main__":
    main()
