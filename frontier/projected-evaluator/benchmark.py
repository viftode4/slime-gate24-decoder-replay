"""Calibrate search cutoffs on separate data and run a paired holdout."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import secrets
import sys

sys.path.insert(0, str(Path(__file__).parent / "bp-osd" / "stronger"))
from evaluate import development_codes, p95, run, systematic_code

ARMS = ("capped", "li_os_osd3", "gcd", "orbgrand")
MATRICES = ("bch-127-64.json", "ccsds-128-64.json")
FULL = (255_000, 440_000, 440_000, 440_000)
IS_PROJECTED = "UCUP_PROJECTED" in os.environ
if IS_PROJECTED:
    ARMS += ("projected", "lc_osd2_dai", "lc_osd4_dai", "fosd_step_8", "fosd_step_16", "pnc_psc", "li_psc", "fosd_step_32", "fosd_step_64", "fosd_step_128")
    FULL += (255_000,) + (440_000,) * 9
GRID = [10_000, 15_000, 20_000, 25_000, 30_000, 35_000, 40_000, 50_000, 65_000,
        85_000, 110_000, 150_000, 210_000, 300_000, 440_000]


def batches(binary, code, seeds, frames, budgets, exact=False):
    for seed in seeds:
        for index, snr in enumerate((1.0, 2.0)):
            yield run(binary, code, (seed << 8) | index, snr, frames,
                      500_000, exact, frontier=budgets)


def calibration(binary, code, home):
    cpu = {}
    for cutoff in GRID:
        limits = (FULL[0], cutoff, cutoff, cutoff)
        cpu[cutoff] = dict.fromkeys(ARMS, 0)
        if IS_PROJECTED:
            limits += (FULL[4],) + (cutoff,) * 9
        for summary, _, _ in batches(binary, code, (930239, 955397), 256, limits):
            for arm in ARMS:
                cpu[cutoff][arm] += summary['metrics'][arm]['cpu_ns']
    candidate_arm = 'projected' if IS_PROJECTED else 'capped'
    candidate_cost = sorted(row[candidate_arm] for row in cpu.values())[len(cpu) // 2]
    targets = {"matched": candidate_cost * 1.03, "upper": candidate_cost * 1.14}
    calibrated = {}
    for panel, target in targets.items():
        limits = [FULL[0]]
        for arm in ARMS[1:]:
            if arm == "projected":
                limits.append(FULL[4])
                continue
            # Interpolate cutoffs using measured total CPU.
            for lo, hi in zip(GRID, GRID[1:]):
                low_cpu, high_cpu = cpu[lo][arm], cpu[hi][arm]
                if low_cpu <= target <= high_cpu and high_cpu > low_cpu:
                    limits.append(round(lo + (hi - lo) * (target - low_cpu) / (high_cpu - low_cpu)))
                    break
            else:
                limits.append(min(GRID, key=lambda cap: abs(cpu[cap][arm] - target)))
        calibrated[panel] = limits
    write(home / "calibration.json", dict(targets=targets, limits=calibrated, cpu=cpu))
    return calibrated


def write(path, data):
    with path.open('x') as out:
        json.dump(data, out, indent=2)
        out.write('\n')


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

    candidates = ("capped", "projected") if IS_PROJECTED else ("capped",)
    return dict(results=results, paired={candidate: paired(candidate) for candidate in candidates})


def evaluation(binary, code, home, seeds, limits):
    for label, budget in (*limits.items(), ("full", FULL)):
        samples = {arm: [] for arm in ARMS}
        by_snr = {}
        with (home / f"{label}-frames.jsonl").open('x') as raw:
            for summary, _, metrics in batches(binary, code, seeds, 256, budget):
                print(json.dumps(dict(summary=summary, per_frame=metrics)), file=raw)
                snr = summary["snr_db"]
                if snr not in by_snr:
                    by_snr[snr] = {arm: [] for arm in ARMS}
                for arm in ARMS:
                    samples[arm].extend(metrics[arm])
                    by_snr[snr][arm].extend(metrics[arm])
        write(home / f"{label}.json", dict(budgets=budget, aggregate=aggregate(samples),
                                          by_snr={snr: aggregate(rows) for snr, rows in by_snr.items()}))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    binary, output = args.binary.resolve(), args.output
    output.mkdir()
    exact_cases = [(label, list(batches(binary, code, (408,), 64, FULL, exact=True)))
                   for label, code in development_codes(True)]
    write(output / "exhaustive.json", [dict(code=label, panels=[panel[0] for panel in panels])
                                      for label, panels in exact_cases])
    calibrations = {}
    for matrix in MATRICES:
        path = Path(matrix)
        destination = output / path.stem
        destination.mkdir()
        code = systematic_code(path)
        limits = calibration(binary, code, destination)
        calibrations[matrix] = (code, destination, limits)
    # Commit the calibration and test seeds separately from channel outcomes.
    manifest = {}
    paths = ("benchmark.py", "replay.py", *MATRICES, "bp-osd/decode.cpp",
             "bp-osd/stronger/compare.cpp", "bp-osd/stronger/evaluate.py",
             "bp-osd/stronger/frontier.cpp")
    if IS_PROJECTED:
        paths += ("bp-osd/stronger/projected.hpp", "bp-osd/stronger/lcosd.hpp", "bp-osd/stronger/skipping.hpp")
    for file in paths:
        manifest[file] = hashlib.sha256(Path(file).read_bytes()).hexdigest()
    for _, destination, _ in calibrations.values():
        path = destination / "calibration.json"
        manifest[str(path)] = hashlib.sha256(path.read_bytes()).hexdigest()
    write(output / "manifest.json", manifest)
    seeds = {name: [secrets.randbits(96) for _ in range(4)] for name in MATRICES}
    write(output / "seeds.json", seeds)
    for name, (code, destination, limits) in calibrations.items():
        evaluation(binary, code, destination, seeds[name], limits)


if __name__ == "__main__":
    main()
