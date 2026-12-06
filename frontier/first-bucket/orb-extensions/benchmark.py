"""Run CPU-matched comparisons on the frozen UCI and gate31 observations."""
import argparse
import csv
import gzip
import hashlib
import importlib.util
import json
from pathlib import Path
import random
import statistics
import subprocess
import sys

HERE = Path(__file__).resolve().parent
FIRST = HERE.parent
UCI = FIRST / "uci-grand"
GATE = FIRST / "independent"

def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load(path):
    return json.loads(path.read_text())


def digest(lines):
    return hashlib.sha256("\n".join(lines).encode()).hexdigest()


def batch_gate(code, seed, snr, frames):
    from evaluate import SCALE, xor_images

    n, rows, generator, information = code
    rng = random.Random(seed)
    sigma = (2 * len(generator) / n * 10 ** (snr / 10)) ** -0.5
    lines = []
    for _ in range(frames):
        sent = xor_images(rng.getrandbits(len(generator)), generator)
        llrs = (round(SCALE * rng.gauss(-1 if sent & (1 << i) else 1, sigma)) for i in range(n))
        lines.append(" ".join([f"{sent:x}", *map(str, llrs)]))
    header = f"{n} {len(rows)} {frames} 500000 {information:x} {2 / (SCALE * sigma**2):.17g}"
    checks = " ".join(f"{row:x}" for row in rows)
    return "\n".join([header, checks, *lines, ""]), lines


def decode(command, stream, arms, frames):
    run = subprocess.run(command, input=stream, text=True, capture_output=True)
    if run.returncode:
        raise RuntimeError(f"{command[0]} exited {run.returncode}: {run.stderr}")
    assert run.stderr.startswith("Segment constraints (4/8/local) ")
    constraints = tuple(map(int, run.stderr.split()[-3:]))
    assert constraints[0] in (2, 3) and constraints[1] in (3, 4)
    assert constraints[1] == constraints[2]
    records = {arm: [] for arm in arms}
    rotated = (arms[index:] + arms[:index] for index in range(len(arms)))
    expected = list(rotated)
    for i, row in enumerate(csv.DictReader(run.stdout.splitlines())):
        arm = row.pop("arm")
        frame, offset = divmod(i, len(arms))
        assert arm == expected[frame % len(arms)][offset]
        result = {field: int(value) for field, value in row.items()}
        assert result["valid"] == 1
        records[arm].append(result)
    assert all(len(rows) == frames for rows in records.values())
    if "hybrid" in records:
        assert all(h["used_rescue"] == h["base_erasure"] == f["base_erasure"] == d["base_erasure"]
                   for h, f, d in zip(records["hybrid"], records["aff4"], records["scl4_dai"], strict=True))
    return records


def case(name, binary, soft_lcosd=False, projected_ablation=False):
    if name.startswith(("bch", "ccsds")):
        sys.path.insert(0, str(FIRST / "bp-osd" / "stronger"))
        from evaluate import systematic_code

        sys.path.insert(0, str(FIRST.parent / "ranked-gcd"))
        metrics = load_module("gate_metrics", FIRST.parent / "ranked-gcd" / "benchmark.py")
        arms = ("projected", "zero", "extended_zero", "orbgrand", "partial", "segmented", "segmented8", "segment_local8")
        if projected_ablation:
            arms += ("gate16", "gate24")
        metrics.ARMS = arms
        protocol = load(GATE / "protocol.json")
        code = systematic_code(FIRST / f"{name}.json")
        recorded = load(GATE / "result.json")["fixtures"][name]["observation_batches"]
        expected = {entry["seed"]: entry["sha256"] for entry in recorded}
        cal_seeds = load(FIRST / "receipt" / "seeds.json")[f"{name}.json"][:2]
        return ([binary / "gate"], "extended_zero", arms, protocol["gates"][name],
                protocol["snr_db"], cal_seeds, protocol["seeds"][name], expected,
                lambda *args: batch_gate(code, *args), metrics.aggregate)
    metrics = load_module("uci_metrics", UCI / "benchmark-hybrid.py")
    arms = (*metrics.ARMS, "partial", "segmented", "segmented8", "segment_local8")
    if soft_lcosd or projected_ablation:
        arms += ("lc2", "lc4")
    if projected_ablation:
        arms += ("gate16", "gate24", "gate24_short")
    metrics.ARMS = arms
    protocol = load(UCI / "protocol.json")
    fixture = (metrics.repetition if name == "repetition"
               else load_module("short_fixture", FIRST / "uci-shortened" / "fixture.py")).Fixture()
    seeds = load(UCI / f"{name}-evaluator-seeds.json")
    expected = dict(zip((base << 8 | i for i in range(len(protocol["ebn0_db"])) for base in seeds),
                        load(UCI / f"{name}-matched" / "result.json")["observation_sha256"], strict=True))
    return ([binary / "uci", format(getattr(fixture, "shortened_mask", 0), "x")], "hybrid", arms, [],
            protocol["ebn0_db"], protocol["calibration_seeds"], seeds, expected,
            lambda *args: metrics.frame_input(fixture, *args), metrics.summarize)


def streams(snrs, seeds, frames, generate):
    for i, snr in enumerate(snrs):
        for base in seeds:
            seed = base << 8 | i
            stream, rows = generate(seed, snr, frames)
            yield snr, seed, digest(rows), stream


def calibrate(command, arms, gates, comparator, development):
    grid = (10000, 14000, 18000, 22000, 26000, 30000, 35000, 41000, 48000,
            60000, 75000, 100000, 150000, 250000, 440000)
    timed = arms[len(gates):] if gates else arms[8:]
    profiles = {}
    for cutoff in grid:
        cpu = dict.fromkeys(arms, 0)
        for _, _, _, stream in development:
            argv = [*command, *map(str, [*gates, *([cutoff] * len(timed))])]
            for arm, rows in decode(argv, stream, arms, 256).items():
                cpu[arm] += sum(row["cpu_ns"] for row in rows)
        profiles[cutoff] = cpu
    target = statistics.median(row[comparator] for row in profiles.values())

    def select(arm, total):
        for lo, hi in zip(grid, grid[1:]):
            left, right = profiles[lo][arm], profiles[hi][arm]
            if left <= total <= right and left < right:
                return round(lo + (hi - lo) * (total - left) / (right - left))
        return min(grid, key=lambda cap: abs(profiles[cap][arm] - total))

    panels = {label: {arm: select(arm, target * ratio) for arm in timed}
              for label, ratio in (("matched", 1.0), ("upper", 1.15))}
    panels["full"] = dict.fromkeys(timed, grid[-1])
    return dict(observation_sha256=[batch[2] for batch in development],
                calibration_cpu_ns=profiles, reference_arm=comparator, target_cpu_ns=target, panels=panels)


def run_panel(command, arms, snrs, batches, summary, output):
    by_snr = {snr: {arm: [] for arm in arms} for snr in snrs}
    observations = []
    with gzip.open(output / "frames.jsonl.gz", "xt", compresslevel=3) as raw:
        for snr, seed, sha256, stream in batches:
            samples = decode(command, stream, arms, 512)
            observations.append(dict(snr=snr, seed=seed, sha256=sha256))
            print(json.dumps(dict(observation=observations[-1], samples=samples)), file=raw)
            for arm, rows in samples.items():
                by_snr[snr][arm].extend(rows)
    total = {arm: [row for snr in snrs for row in by_snr[snr][arm]] for arm in arms}
    return dict(observations=observations, aggregate=summary(total),
                by_snr={str(snr): summary(rows) for snr, rows in by_snr.items()})


def write(path, data):
    with path.open("x") as out:
        json.dump(data, out, indent=2)
        out.write("\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", choices=("bch-127-64", "ccsds-128-64", "repetition", "shortened"))
    parser.add_argument("binaries", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--projected-reference", action="store_true",
                        help="match UCI shortening to standalone projected decoding")
    parser.add_argument("--soft-lcosd", action="store_true", help="use a UCI binary with the soft LC-OSD arms")
    parser.add_argument("--projected-ablation", action="store_true", help="use the UCI search ablation binary")
    parser.add_argument("--fresh-seed", type=int, help="draw independent evaluator seeds from this master value")
    args = parser.parse_args()
    if False:
        pass
    if args.soft_lcosd and args.fixture not in ("shortened", "repetition"):
        parser.error("--soft-lcosd requires a UCI fixture")
    command, comparator, arms, gates, snrs, cal_seeds, seeds, hashes, generate, summary = case(
        args.fixture, args.binaries.resolve(), args.soft_lcosd, args.projected_ablation)
    if args.projected_reference or args.projected_ablation:
        comparator = "projected"
    if args.fresh_seed is not None:
        draw = random.Random(args.fresh_seed)
        seeds = [draw.randrange(1 << 24, 1 << 40) for _ in seeds]
        hashes = None
    assert set(cal_seeds).isdisjoint(seeds)
    args.output.mkdir()
    receipt = calibrate(command, arms, gates, comparator, list(streams(snrs, cal_seeds, 256, generate)))
    write(args.output / "calibration.json", receipt)
    print(args.fixture, receipt["panels"], flush=True)
    batches = list(streams(snrs, seeds, 512, generate))
    if hashes is not None:
        assert {seed: sha256 for _, seed, sha256, _ in batches} == hashes
    else:
        write(args.output / "fresh-observations.json", {str(s): h for _, s, h, _ in batches})
    for label, limits in receipt["panels"].items():
        folder = args.output / label
        folder.mkdir()
        argv = [*command, *map(str, [*gates, *limits.values()])]
        results = run_panel(argv, arms, snrs, batches, summary, folder)
        write(folder / "result.json", dict(cutoffs_ns=limits, gates=gates, **results))
        print(args.fixture, label, [(arm, row["frame_error"], row["cpu_ns"])
                                    for arm, row in results["aggregate"]["results"].items()], flush=True)
