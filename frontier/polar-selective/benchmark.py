"""Freeze selective list escalation on development observations, then test on fresh frames."""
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

ARMS = ("seeded", "scl4", "selective", "list_only")
DEV = (341782, 289124, 735731, 578421, 333120, 219540, 144638, 432798)
COSTS = tuple(1000 * x for x in (0, 8, 12, 16, 20, 24, 28, 32, 36, 40, 48, 56, 64))
GAPS = tuple(1000 * x for x in (1, 2, 4, 6, 8, 12, 16, 24, 32, 1_000_000))
CAP = 0.96


def collect(binary, seeds, frames, options, code):
    samples = {arm: [] for arm in ARMS}
    digests = []
    for seed, (index, snr) in itertools.product(seeds, enumerate((1.0, 2.0))):
        summary, _, metrics = run(binary, code, (seed << 8) | index, snr, frames,
                                 500_000, False, frontier=options)
        digests.append(summary["observation_sha256"])
        for arm in ARMS:
            samples[arm].extend(metrics[arm])
    if len(set(digests)) != len(digests):
        raise ValueError("duplicate observation batches")
    return samples, digests


def calibrate(rows, cpu_limit, hybrid):
    base_cpu = sum(r["cpu_ns"] - r["extra_ns"] for r in rows)
    base_errors = sum(r["base_error"] for r in rows)
    extra = [(r["base_cost"], r["list_gap"], r["changed"],
              r["extra_ns"], r["frame_error"] - r["base_error"])
             for r in rows if r["escalated"]]
    grid = []
    for cost, gap, unchanged in itertools.product(COSTS, GAPS, (0, 1) if hybrid else (0,)):
        selected = [(time, errors) for c, g, d, time, errors in extra
                    if c >= cost and g <= gap and not (unchanged and d)]
        cpu = base_cpu + sum(t for t, _ in selected)
        errors = base_errors + sum(e for _, e in selected)
        grid.append(dict(gate=[cost, gap, unchanged], errors=errors,
                         cpu_ns=cpu, escalations=len(selected)))
    feasible = [row for row in grid if row["cpu_ns"] <= cpu_limit]
    if not feasible:
        raise ValueError("CPU calibration found no feasible gate")
    return min(feasible, key=lambda row: (row["errors"], row["cpu_ns"], row["gate"])), grid


def summary(samples):
    results = {}
    for arm, rows in samples.items():
        times = [r["cpu_ns"] for r in rows]
        fields = ("valid", "frame_error", "info_errors", "bit_errors", "escalated", "extra_ns")
        results[arm] = {key: sum(row[key] for row in rows) for key in fields}
        results[arm].update(frames=len(rows), cpu_ns=sum(times), p95_cpu_ns=p95(times),
                            max_cpu_ns=max(times), over_budget=sum(value > 500_000 for value in times))
    contrasts = {}
    for left, right in (("selective", "scl4"), ("selective", "seeded"),
                        ("selective", "list_only"), ("seeded", "scl4"), ("list_only", "scl4")):
        wins = losses = 0
        for a, b in zip(samples[left], samples[right], strict=True):
            diff = b["frame_error"] - a["frame_error"]
            wins += diff == 1
            losses += diff == -1
        total = wins + losses
        p = min(1., 2 * sum(math.comb(total, i) for i in range(min(wins, losses) + 1)) / (1 << total))
        contrasts[f"{left}/{right}"] = dict(left_only=wins, right_only=losses, p=p)
    return dict(results=results, paired=contrasts)


def save(path, data):
    with path.open("x") as stream:
        json.dump(data, stream, indent=2)
        stream.write("\n")


def main():
    binary, output = (Path(arg).resolve() for arg in sys.argv[1:])
    output.mkdir()
    code = polar_code()
    samples, digests = collect(binary, DEV, 512, (0, 0, 0, 0, 0, 1), code)
    baseline = sum(r["cpu_ns"] for r in samples["scl4"])
    limit = CAP * baseline
    hybrid, hybrid_grid = calibrate(samples["selective"], limit, True)
    list_only, list_grid = calibrate(samples["list_only"], limit, False)
    options = (*hybrid["gate"], *list_only["gate"][:2], 0)
    save(output / "freeze.json", dict(
        manifest_sha256=hashlib.sha256(Path("SHA256SUMS").read_bytes()).hexdigest(),
        binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
        options=options, cpu_fraction=CAP, calibration_digests=digests,
        calibration=summary(samples), hybrid=hybrid, list_only=list_only,
        hybrid_grid=hybrid_grid, list_grid=list_grid))
    fresh = [secrets.randbits(96) for _ in range(16)]
    save(output / "seeds.json", fresh)
    heldout, holdout_digests = collect(binary, fresh, 1024, options, code)
    if set(digests).intersection(holdout_digests):
        raise ValueError("evaluation overlapped calibration")
    result = summary(heldout)
    by_snr = {}
    for index, snr in enumerate((1.0, 2.0)):
        by_snr[str(snr)] = summary({
            arm: [r for batch in range(index, len(holdout_digests), 2)
                  for r in rows[1024 * batch:1024 * (batch + 1)]]
            for arm, rows in heldout.items()})
    save(output / "result.json", dict(result, digests=holdout_digests, by_snr=by_snr))


if __name__ == "__main__":
    main()
