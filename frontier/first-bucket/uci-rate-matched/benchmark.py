"""Paired replay for the repeated 5G UCI fixture."""
import argparse
import csv
import gzip
import hashlib
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "crc-evaluator"))
from replay import ARMS, CEILING_NS, controls, summary

from fixture import A, CRC, E, K, LENGTH, Fixture


def frame_input(fixture, seed, snr, frames):
    header = (f"{fixture.n} {len(fixture.checks)} {len(fixture.frozen)} "
              f"{frames} {CEILING_NS} {fixture.payload_mask:x}")
    checks = " ".join(f"{row:x}" for row in fixture.checks)
    lines = []
    for sent, combined, scale in fixture.batch(seed, snr, frames):
        lines.append(f"{sent:x} {' '.join(map(str, combined))}")
    return f"{header} {scale:.17g}\n{checks}\n" + "\n".join(lines) + "\n", lines


def decode(binary, stream, frames):
    proc = subprocess.run([binary], input=stream, text=True, capture_output=True, check=True)
    records = {arm: [] for arm in ARMS}
    for entry in csv.DictReader(proc.stdout.splitlines()):
        row = {field: int(value) for field, value in entry.items() if field != "arm"}
        assert row["valid"] + row["erasure"] == 1
        assert not row["erasure"] or row["frame_error"] == 1
        records[entry["arm"]].append(row)
    assert all(len(value) == frames for value in records.values())
    return records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("seeds", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir()
    binary = args.binary.resolve()
    fixture = Fixture()
    protocol = json.loads((HERE / "protocol.json").read_text())
    seeds = json.loads(args.seeds.read_text())
    assert len(set(seeds)) == protocol["seed_count"]
    frames = protocol["frames_per_seed"]
    exact = controls(binary)
    print("512 small-code exact controls passed", flush=True)
    totals = {arm: [] for arm in ARMS}
    panels = {}
    batches = []
    seen = set()
    with gzip.open(args.output / "per-frame.jsonl.gz", "xt", compresslevel=3) as raw:
        for index, snr in enumerate(protocol["ebn0_db"]):
            panel = {arm: [] for arm in ARMS}
            for base in seeds:
                seed = base << 8 | index
                stream, lines = frame_input(fixture, seed, snr, frames)
                digest = hashlib.sha256("\n".join(lines).encode()).hexdigest()
                for line in lines:
                    observed = line.split(" ", 1)[1]
                    assert observed not in seen
                    seen.add(observed)
                samples = decode(binary, stream, frames)
                entry = dict(ebn0_db=snr, seed=seed, observation_sha256=digest)
                batches.append(entry)
                print(json.dumps(dict(batch=entry, samples=samples)), file=raw)
                for arm, rows in samples.items():
                    panel[arm].extend(rows)
                    totals[arm].extend(rows)
            panels[str(snr)] = summary(panel)
            print(snr, [(arm, row["frame_error"], row["cpu_ns"])
                        for arm, row in panels[str(snr)]["results"].items()], flush=True)
    data = dict(A=A, K=K, N=fixture.n, E=E, crc_bits=LENGTH, crc_hex=hex(CRC), protocol=protocol,
                controls=exact, batches=batches, unique_observations=len(seen),
                aggregate=summary(totals), by_snr=panels)
    (args.output / "result.json").write_text(json.dumps(data, indent=2) + "\n")


if __name__ == "__main__":
    main()
