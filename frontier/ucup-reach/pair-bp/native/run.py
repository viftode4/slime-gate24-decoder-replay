"""Generate fixed, disjoint calibration/evaluation observations and run the paired replay."""

import csv
import hashlib
import json
import math
from pathlib import Path
import random
import resource
import subprocess
import sys
import time

SIZES = (648, 1944, 3888)
CHANNELS = ((6.7, 7), (8.3, 8))
ROUNDS = (8, 10, 12, 14, 16, 20, 22, 24, 26, 28, 32)
TARGET_RATIO = 0.97
CALIBRATION = 32
EVALUATION = 144


def logaddexp(a, b):
    return max(a, b) + math.log1p(math.exp(-abs(a - b)))


def fixture(path, n, frames, snr, degree, seed):
    rng = random.Random(seed)
    k = n // 2
    checks = [[] for _ in range(k)]
    used = [set() for _ in range(k)]
    for _ in range(degree):
        layer = list(range(k))
        rng.shuffle(layer)
        for i in range(k):
            if layer[i] in used[i]:
                while True:
                    j = rng.randrange(k)
                    if layer[j] not in used[i] and layer[i] not in used[j]:
                        layer[i], layer[j] = layer[j], layer[i]
                        break
        for bit, check in enumerate(layer):
            used[bit].add(check)
            checks[check].append(bit)
    assert all(len(set(check)) == degree for check in checks)
    scale = .1 * 10 ** (.1 * snr)
    stddev = (.5 / scale) ** .5
    with path.open("w") as obs, path.with_suffix(".a").open("w") as labels:
        print(n, k, frames, snr, file=obs)
        for row, neighbors in enumerate(checks):
            bits = ["0"] * n
            bits[k + row] = "1"
            for bit in neighbors:
                bits[bit] = "1"
            obs.write(" ".join(bits) + "\n")
        for _ in range(frames):
            truth = [rng.getrandbits(1) for _ in range(k)]
            truth.extend(sum(truth[j] for j in check) % 2 for check in checks)
            labels.write(" ".join(map(str, truth)) + "\n")
            llrs = []
            for sign, amplitude in zip(truth[::2], truth[1::2]):
                noisy = (1 - 2 * sign) * (3 - 2 * amplitude) + rng.gauss(0, stddev)
                negative_outer, negative_inner, positive_inner, positive_outer = (
                    -scale * (noisy - level) ** 2 for level in (-3, -1, 1, 3))
                llrs.extend((
                    logaddexp(positive_outer, positive_inner) - logaddexp(negative_outer, negative_inner),
                    logaddexp(positive_outer, negative_outer) - logaddexp(positive_inner, negative_inner),
                ))
            obs.write(" ".join(f"{llr:.9f}" for llr in llrs) + "\n")


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def replay(trace, path, rounds, frames):
    votes = path.with_suffix(".votes")
    start = resource.getrusage(resource.RUSAGE_CHILDREN)
    with path.open("rb") as stream, votes.open("wb") as out:
        subprocess.run([trace, "0", str(frames)], stdin=stream, stdout=out, check=True)
    end = resource.getrusage(resource.RUSAGE_CHILDREN)
    vote_cpu = (end.ru_utime + end.ru_stime) - (start.ru_utime + start.ru_stime)

    records = path.with_suffix(".csv")
    with path.open("rb") as stream, records.open("wb") as out:
        subprocess.run(["./native", votes, path.with_suffix(".a"), *map(str, rounds)],
                       stdin=stream, stdout=out, check=True)

    arms = (50, *rounds)
    grouped = {i: {} for i in range(len(arms))}
    with records.open() as stream:
        for record in csv.DictReader(stream):
            row = {k: int(v) for k, v in record.items()}
            arm, frame = row["arm"], row["frame"]
            assert row["rounds"] == arms[arm] and frame not in grouped[arm]
            grouped[arm][frame] = row
    assert all(set(rows) == set(range(frames)) for rows in grouped.values())
    baseline = grouped[0]
    assert all(row["vote_errors"] == baseline[i]["vote_errors"]
               for arm in grouped.values() for i, row in arm.items())
    summary = {}
    for arm, rows in grouped.items():
        total = sum(row["cpu_ns"] for row in rows.values())
        times = sorted(row["cpu_ns"] for row in rows.values())
        summary[arm] = {
            "rounds": arms[arm],
            "cpu_ns": total,
            "p95_ns": times[math.ceil(.95 * frames) - 1],
            "frame_errors": sum(row["errors"] > 0 for row in rows.values()),
            "bit_errors": sum(row["errors"] for row in rows.values()),
            "truth_reached_on_failed_votes": sum(
                row["vote_errors"] > 0 and row["reach"] == 0 for row in rows.values()),
            "wins_vs_scalar": sum(
                row["errors"] == 0 < baseline[i]["errors"] for i, row in rows.items()),
            "losses_vs_scalar": sum(
                baseline[i]["errors"] == 0 < row["errors"] for i, row in rows.items()),
            "rescued_votes": sum(row["errors"] == 0 < row["vote_errors"] for row in rows.values()),
            "regressed_votes": sum(row["vote_errors"] == 0 < row["errors"] for row in rows.values()),
        }
    return {
        "frames": frames,
        "vote": {
            "cpu_s": vote_cpu,
            "frame_errors": sum(row["vote_errors"] > 0 for row in baseline.values()),
            "bit_errors": sum(row["vote_errors"] for row in baseline.values()),
        },
        "arms": summary,
        "hashes": {p.name: digest(p) for p in (path, path.with_suffix(".a"), votes, records)},
    }


def main():
    trace = str(Path(sys.argv[1]).resolve())
    root = Path(sys.argv[2])
    root.mkdir(exist_ok=True)
    results = {"calibration": {}, "evaluation": {}, "protocol": {}}
    started = time.monotonic()
    for snr, degree in CHANNELS:
        for n in SIZES:
            key = f"{n}-snr{snr}"
            offset = n + int(100 * snr)
            calibration_seed, evaluation_seed = 42741000 + offset, 77405000 + offset
            for split, frames, seed in (("calibration", CALIBRATION, calibration_seed),
                                        ("evaluation", EVALUATION, evaluation_seed)):
                path = root / f"{split}-{key}.in"
                rounds = ROUNDS if split == "calibration" else (selected,)
                fixture(path, n, frames, snr, degree, seed)
                result = replay(trace, path, rounds, frames)
                results[split][key] = result
                if split == "calibration":
                    arms = result["arms"]
                    allowed = [x["rounds"] for arm, x in arms.items()
                               if arm and x["cpu_ns"] <= TARGET_RATIO * arms[0]["cpu_ns"]]
                    if not allowed:
                        raise RuntimeError(f"No matched candidate for {key}")
                    selected = max(allowed)
            results["protocol"][key] = {
                "calibration_seed": calibration_seed, "evaluation_seed": evaluation_seed,
                "selected_joint_rounds": selected, "degree": degree,
            }
            print(key, f"joint={selected}", f"elapsed={time.monotonic() - started:.1f}", file=sys.stderr)
    print(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
