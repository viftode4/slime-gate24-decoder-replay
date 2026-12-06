"""Same-CPU paired CRC-erasure routing comparison."""
import argparse
import csv
import gzip
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "uci-rate-matched"))
from benchmark import frame_input
import fixture as repetition

ARMS = ("aff4", "aff8", "aff16", "aff32", "aff_adaptive", "projected", "rescue", "hybrid",
        "gcd", "soft_dai", "orbgrand", "scl4_dai")


def profile(rows):
    elapsed = sorted(x["cpu_ns"] for x in rows)
    data = {field: sum(row[field] for row in rows) for field in (
        "frame_error", "payload_errors", "codeword_errors", "base_erasure", "escalated", "invalid_frozen", "used_rescue")}
    return dict(data, frames=len(rows), cpu_ns=sum(elapsed),
                p95_cpu_ns=elapsed[math.ceil(0.95 * len(elapsed)) - 1],
                max_cpu_ns=elapsed[-1], above_500us=sum(t > 500000 for t in elapsed))


def summarize(samples):
    results = {arm: profile(rows) for arm, rows in samples.items()}
    paired = {}
    for candidate in ("projected", "rescue", "hybrid"):
        for control in ARMS:
            if control == candidate:
                continue
            wins = losses = 0
            for a, b in zip(samples[candidate], samples[control], strict=True):
                diff = b["frame_error"] - a["frame_error"]
                wins += diff == 1
                losses += diff == -1
            n = wins + losses
            p = min(1.0, 2 * sum(math.comb(n, i) for i in range(min(wins, losses) + 1)) / (1 << n))
            paired[f"{candidate}/{control}"] = dict(candidate_only=wins, control_only=losses, p=p)
    return dict(results=results, paired=paired)


BASELINES = ARMS[-4:]


def run_batch(command, stream, frames):
    run = subprocess.run(command, input=stream, text=True, capture_output=True, check=True)
    samples = {arm: [] for arm in ARMS}
    for row in csv.DictReader(run.stdout.splitlines()):
        arm = row.pop("arm")
        result = {field: int(value) for field, value in row.items()}
        assert result["valid"] == 1 and result["erasure"] == 0
        samples[arm].append(result)
    assert all(len(value) == frames for value in samples.values())
    assert all(h["used_rescue"] == h["base_erasure"] == f["base_erasure"] == d["base_erasure"]
               for h, f, d in zip(samples["hybrid"], samples["aff4"], samples["scl4_dai"], strict=True))
    return samples


def calibrate(command, args, protocol, fixture):
    if args.output.exists():
        raise FileExistsError(args.output)
    seeds = protocol["calibration_seeds"]
    frames = protocol["calibration_frames_per_seed"]
    streams = []
    hashes = []
    for index, snr in enumerate(protocol["ebn0_db"]):
        for base in seeds:
            stream, lines = frame_input(fixture, base << 8 | index, snr, frames)
            streams.append(stream)
            hashes.append(hashlib.sha256("\n".join(lines).encode()).hexdigest())
    profiles = {}
    for limit in protocol["calibration_limits_ns"]:
        elapsed = {arm: 0 for arm in ARMS}
        errors = {arm: 0 for arm in ARMS}
        for stream in streams:
            for arm, rows in run_batch([*command, *([str(limit)] * len(BASELINES))], stream, frames).items():
                elapsed[arm] += sum(row["cpu_ns"] for row in rows)
                errors[arm] += sum(row["frame_error"] for row in rows)
        profiles[limit] = {arm: dict(cpu_ns=elapsed[arm], frame_errors=errors[arm]) for arm in ARMS}
    target = sorted(rows["hybrid"]["cpu_ns"] for rows in profiles.values())[len(profiles)//2]
    selection = {}
    for panel, ratio in (("matched", 1.), ("upper", 1.15)):
        selection[panel] = {arm: min(profiles, key=lambda val: abs(profiles[val][arm]["cpu_ns"] - ratio * target))
                            for arm in BASELINES}
    selection["full"] = dict.fromkeys(BASELINES, max(profiles))
    args.output.write_text(json.dumps(dict(observation_sha256=hashes, target_cpu_ns=target,
                                           profiles=profiles, selection=selection), indent=2) + "\n")
    print(selection, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("seeds", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--shortened", type=Path)
    parser.add_argument("--calibrate", action="store_true")
    parser.add_argument("--cutoffs", type=Path)
    parser.add_argument("--panel", choices=("matched", "upper", "full"))
    args = parser.parse_args()
    if args.shortened:
        spec = importlib.util.spec_from_file_location("shortened_fixture", args.shortened)
        fixture_module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(fixture_module)
    else:
        fixture_module = repetition
    fixture = fixture_module.Fixture()
    fixed_zero = getattr(fixture, "shortened_mask", 0)
    command = [args.binary.resolve(), format(fixed_zero, "x")]
    protocol = json.loads((HERE / "protocol.json").read_text())
    assert tuple(protocol["arms"]) == ARMS
    if args.calibrate:
        calibrate(command, args, protocol, fixture)
        return
    cutoffs = json.loads(args.cutoffs.read_text())["selection"][args.panel]
    command.extend(str(cutoffs[arm]) for arm in BASELINES)
    args.output.mkdir()
    seeds = json.loads(args.seeds.read_text())
    assert not set(seeds) & set(protocol["calibration_seeds"])
    assert len(set(seeds)) == protocol["seed_count"]
    frames = protocol["frames_per_seed"]
    all_samples = {arm: [] for arm in ARMS}
    panels = {}
    unique = set()
    hashes = []
    with gzip.open(args.output / "per-frame.jsonl.gz", "xt", compresslevel=3) as raw:
        for index, snr in enumerate(protocol["ebn0_db"]):
            panel = {arm: [] for arm in ARMS}
            for base in seeds:
                seed = base << 8 | index
                stream, lines = frame_input(fixture, seed, snr, frames)
                digest = hashlib.sha256("\n".join(lines).encode()).hexdigest()
                hashes.append(digest)
                for line in lines:
                    observed = line.split(" ", 1)[1]
                    assert observed not in unique
                    unique.add(observed)
                samples = run_batch(command, stream, frames)
                print(json.dumps(dict(snr=snr, seed=seed, observation_sha256=digest, samples=samples)), file=raw)
                for arm, rows in samples.items():
                    panel[arm].extend(rows)
                    all_samples[arm].extend(rows)
            tables = summarize(panel)
            panels[str(snr)] = tables
            print(snr, [(arm, row["frame_error"], row["cpu_ns"])
                        for arm, row in tables["results"].items()], flush=True)
    data = dict(A=fixture_module.A, K=fixture_module.K, N=fixture.n, E=fixture_module.E,
                seeds=seeds, observation_sha256=hashes, cutoffs_ns=cutoffs,
                unique_observations=len(unique), aggregate=summarize(all_samples), by_snr=panels)
    (args.output / "result.json").write_text(json.dumps(data, indent=2) + "\n")


if __name__ == "__main__":
    main()
