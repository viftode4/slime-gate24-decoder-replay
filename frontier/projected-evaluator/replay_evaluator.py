"""Replay evaluator-owned streams using the frozen projected decoder."""
import argparse
import hashlib
import json
from pathlib import Path

from benchmark import ARMS, FULL, aggregate, batches, calibration, systematic_code, write


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("inputs", type=Path)
    parser.add_argument("receipt", type=Path)
    args = parser.parse_args()
    binary = args.binary.resolve()
    cases = {}
    args.receipt.mkdir()
    for family in ("bch", "ccsds"):
        folder = args.receipt / family
        folder.mkdir()
        matrix = args.inputs / f"{family}.matrix.json"
        code = systematic_code(matrix)
        cases[family] = matrix, code, calibration(binary, code, folder)
    write(args.receipt / "freeze.json", dict(binary_sha256=digest(binary),
          source_manifest_sha256=digest(Path("SHA256SUMS")),
          calibration_sha256={f: digest(args.receipt / f / "calibration.json") for f in cases}))
    for family, (matrix, code, limits) in cases.items():
        streams = args.inputs / f"{family}.streams.json"
        seeds = json.loads(streams.read_text())
        if (len(seeds) != 4 or len(set(seeds)) != 4 or any(type(seed) is not int for seed in seeds)
                or set(seeds).intersection((930239, 955397))):
            raise ValueError("invalid or overlapping evaluator seeds")
        with (args.inputs / f"{family}.digests.jsonl").open() as source:
            expected = [json.loads(line)["summary"]["observation_sha256"] for line in source]
        if len(set(expected)) != 8:
            raise ValueError("expected eight distinct original batch digests")
        results = {}
        for label, budget in (*limits.items(), ("full", FULL)):
            samples = {arm: [] for arm in ARMS}
            by_snr = {}
            seen = []
            for summary, _, metrics in batches(binary, code, seeds, 256, budget):
                seen.append(summary["observation_sha256"])
                snr_samples = by_snr.setdefault(summary["snr_db"], {arm: [] for arm in ARMS})
                for arm in ARMS:
                    samples[arm].extend(metrics[arm])
                    snr_samples[arm].extend(metrics[arm])
            if seen != expected:
                raise ValueError(f"{family} {label} differs from the original observations")
            results[label] = dict(budgets=budget, aggregate=aggregate(samples),
                                  by_snr={snr: aggregate(rows) for snr, rows in by_snr.items()})
        write(args.receipt / family / "result.json", dict(
            matrix_sha256=digest(matrix), streams_sha256=digest(streams),
            observation_sha256=expected, panels=results))


if __name__ == "__main__":
    main()
