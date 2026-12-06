"""Check the upstream SCL adapter on the frozen N128/E144 UCI fixture."""

import argparse
import csv
import gzip
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "uci-rate-matched"))
from benchmark import frame_input
from fixture import Fixture

ARMS = ("aff3ct4", "aff3ct8")


def decode(binary, stream, count):
    run = subprocess.run([binary], input=stream, text=True, capture_output=True, check=True)
    by_arm = {arm: [] for arm in ARMS}
    for record in csv.DictReader(run.stdout.splitlines()):
        arm = record.pop("arm")
        row = {key: int(value) for key, value in record.items()}
        assert row["valid"] + row["erasure"] == 1
        assert not row["erasure"] or row["frame_error"] == 1
        by_arm[arm].append(row)
    assert all(len(rows) == count for rows in by_arm.values())
    return by_arm


def summarize(rows):
    times = sorted(row["cpu_ns"] for row in rows)
    fields = ("frame_error", "payload_errors", "codeword_errors", "erasure", "valid")
    counts = {field: sum(row[field] for row in rows) for field in fields}
    return dict(counts, frames=len(times), cpu_ns=sum(times), max_cpu_ns=times[-1],
                p95_cpu_ns=times[math.ceil(0.95 * len(times)) - 1],
                over_500us=sum(t > 500000 for t in times))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir()
    binary = args.binary.resolve()
    protocol = json.loads((HERE / "protocol.json").read_text())
    fixture = Fixture()
    count = protocol["frames_per_seed"]
    noiseless, _ = frame_input(fixture, protocol["noiseless_seed"], 80., count)
    for rows in decode(binary, noiseless, count).values():
        assert not any(row["frame_error"] for row in rows)
    print("Noiseless rate-matched fixture verified", flush=True)
    total = {arm: [] for arm in ARMS}
    seen = set()
    chunks = []
    panels = {}
    with gzip.open(args.output / "per-frame.jsonl.gz", "xt", compresslevel=3) as raw:
        for index, snr in enumerate(protocol["ebn0_db"]):
            batch_rows = {arm: [] for arm in ARMS}
            for root_seed in protocol["seeds"]:
                seed = root_seed << 8 | index
                stream, lines = frame_input(fixture, seed, snr, count)
                digest = hashlib.sha256("\n".join(lines).encode()).hexdigest()
                for line in lines:
                    observed = line.split(" ", 1)[1]
                    assert observed not in seen
                    seen.add(observed)
                rows = decode(binary, stream, count)
                entry = dict(ebn0_db=snr, seed=seed, observation_sha256=digest)
                chunks.append(entry)
                print(json.dumps(dict(batch=entry, samples=rows)), file=raw)
                for arm in ARMS:
                    batch_rows[arm].extend(rows[arm])
                    total[arm].extend(rows[arm])
            panels[str(snr)] = {arm: summarize(rows) for arm, rows in batch_rows.items()}
    result = dict(protocol=protocol, batches=chunks, distinct_observations=len(seen),
                  aggregate={arm: summarize(rows) for arm, rows in total.items()}, by_snr=panels)
    (args.output / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result["aggregate"]), flush=True)


if __name__ == "__main__":
    main()
