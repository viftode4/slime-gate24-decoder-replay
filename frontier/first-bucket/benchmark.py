"""Freeze threshold calibration and test cheap zero-residual triple searches."""
import argparse
import hashlib
import json
from pathlib import Path
import secrets
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "bp-osd" / "stronger"))
from evaluate import development_codes, systematic_code
sys.path.insert(0, str(HERE.parent / "ranked-gcd"))
from benchmark import batches, evaluation, write
import benchmark as harness

harness.ARMS = ("projected", "zero", "extended_zero")
MATRICES = ("bch-127-64.json", "ccsds-128-64.json")
GATES = (18, 21, 24, 27, 29, 31, 32)


def calibration(binary, code, output):
    totals = {}
    for gate in GATES:
        readings = dict.fromkeys(harness.ARMS)
        for arm in readings:
            readings[arm] = {"cpu_ns": 0, "frame_error": 0}
        for summary, _, _ in batches(binary, code, (8197063, 2248700), 384, (32, gate, gate)):
            for arm, metrics in readings.items():
                for field in metrics:
                    metrics[field] += summary["metrics"][arm][field]
        totals[gate] = readings
    limits = [32]
    for arm in harness.ARMS[1:]:
        def cpu_ratio(gate):
            return totals[gate][arm]["cpu_ns"] / totals[gate]["projected"]["cpu_ns"]

        eligible = [gate for gate in GATES if cpu_ratio(gate) <= 1.01]
        if eligible:
            limits.append(min(eligible, key=lambda gate: (totals[gate][arm]["frame_error"], cpu_ratio(gate))))
        else:
            limits.append(min(GATES, key=cpu_ratio))
    write(output / "calibration.json", dict(gates=limits, totals=totals, eligible_ratio=1.01))
    return limits


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    binary, output = args.binary.resolve(), args.output
    output.mkdir()
    controls = [
        {"code": label, "panels": [case[0] for case in batches(binary, code, (521037,), 64, (32, 18, 18), exact=True)]}
        for label, code in development_codes(True)
    ]
    write(output / "exhaustive.json", controls)
    selected = {}
    for matrix in MATRICES:
        path = HERE / matrix
        destination = output / path.stem
        destination.mkdir()
        code = systematic_code(path)
        selected[matrix] = (code, destination, calibration(binary, code, destination))
    paths = [HERE / "benchmark.py", HERE / "replay.py", HERE.parent / "ranked-gcd/benchmark.py"]
    paths += [HERE / path for path in MATRICES]
    paths += sorted((HERE / "bp-osd").rglob("*.cpp"))
    paths += sorted((HERE / "bp-osd").rglob("*.hpp"))
    paths += [HERE / "bp-osd/stronger/evaluate.py"]
    paths += sorted(output.glob("*/calibration.json"))
    manifest = {str(path.relative_to(HERE.parent) if path.is_absolute() else path):
                hashlib.sha256(path.read_bytes()).hexdigest() for path in paths}
    write(output / "manifest.json", manifest)
    seeds = {name: [secrets.randbits(96) for _ in range(4)] for name in MATRICES}
    write(output / "seeds.json", seeds)
    harness.FULL = (32, 18, 18)
    for name, (code, destination, limits) in selected.items():
        evaluation(binary, code, destination, seeds[name], {"matched": limits})


if __name__ == "__main__":
    main()
