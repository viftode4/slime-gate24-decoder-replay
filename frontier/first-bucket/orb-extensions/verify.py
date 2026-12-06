"""Recompute paired comparisons and verify aggregate evidence from raw frame records."""
import argparse
import gzip
import json
import math
from pathlib import Path


def paired(a, b):
    wins = sum(x < y for x, y in zip(a, b, strict=True))
    losses = sum(x > y for x, y in zip(a, b, strict=True))
    n = wins + losses
    item = total = 1
    for i in range(1, min(wins, losses) + 1):
        item = item * (n - i + 1) // i
        total += item
    return wins, losses, min(1.0, 2 * total / (1 << n))


def verify_metrics(stats, error, elapsed):
    for arm, row in stats.items():
        times = sorted(elapsed[arm])
        assert len(times) == row["frames"] and sum(times) == row["cpu_ns"]
        assert sum(error[arm]) == row["frame_error"]
        assert times[-1] == row["max_cpu_ns"] and times[math.ceil(0.95 * len(times)) - 1] == row["p95_cpu_ns"]
        key = "above_500us" if "above_500us" in row else "over_budget"
        assert sum(x > 500000 for x in times) == row[key]


def verify(folder):
    calibration = json.loads((folder.parent / "calibration.json").read_text())
    result = json.loads((folder / "result.json").read_text())
    assert result["cutoffs_ns"] == calibration["panels"][folder.name]
    gates = {"bch-127-64": [32, 27, 31], "ccsds-128-64": [32, 29, 31]}
    assert result["gates"] == gates.get(folder.parent.name, [])
    aggregate = result["aggregate"]["results"]
    observations = []
    error = {arm: [] for arm in aggregate}
    elapsed = {arm: [] for arm in aggregate}
    with gzip.open(folder / "frames.jsonl.gz", "rt") as raw:
        for line in raw:
            batch = json.loads(line)
            observations.append(batch["observation"])
            assert set(batch["samples"]) == set(aggregate)
            for arm, rows in batch["samples"].items():
                assert len(rows) == 512 and all(row["valid"] == 1 for row in rows)
                error[arm].extend(row["frame_error"] for row in rows)
                elapsed[arm].extend(row["cpu_ns"] for row in rows)
    assert observations == result["observations"]
    assert len({batch["sha256"] for batch in observations}) == len(observations)
    verify_metrics(aggregate, error, elapsed)
    for snr, panel in result["by_snr"].items():
        indices = [i for i, batch in enumerate(observations) if batch["snr"] == float(snr)]
        snr_errors = {arm: [x for i in indices for x in values[512*i:512*(i+1)]]
                      for arm, values in error.items()}
        snr_elapsed = {arm: [x for i in indices for x in values[512*i:512*(i+1)]]
                       for arm, values in elapsed.items()}
        verify_metrics(panel["results"], snr_errors, snr_elapsed)
    return observations, aggregate, error


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    for fixture in ("bch-127-64", "ccsds-128-64", "repetition", "shortened"):
        compare = "hybrid" if fixture in ("repetition", "shortened") else "extended_zero"
        controls = [compare, "orbgrand", "partial", "segmented", "segmented8", "segment_local8"]
        hashes = None
        for panel in ("matched", "upper", "full"):
            observations, rows, error = verify(args.out / fixture / panel)
            assert hashes is None or hashes == observations
            hashes = observations
            print(fixture, panel)
            for arm in controls:
                wins, losses, p = paired(error[compare], error[arm])
                row = rows[arm]
                key = "above_500us" if "above_500us" in row else "over_budget"
                probability = f"p={p:.3g}" if p else "p<1e-300"
                print(f"{arm:15} {row['frame_error']:5} FE {row['cpu_ns']/1e6:7.2f} ms "
                      f"{row[key]:2} breaches  {wins:5}:{losses:<5} {probability}")
