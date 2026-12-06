"""Replay frozen first-bucket gates on disjoint evaluator streams."""

import argparse
import gzip
import json
from pathlib import Path
import sys


HERE = Path(__file__).resolve().parent
FIRST_BUCKET = HERE.parent
sys.path.insert(0, str(FIRST_BUCKET / "bp-osd" / "stronger"))
from evaluate import systematic_code

sys.path.insert(0, str(FIRST_BUCKET.parent / "ranked-gcd"))
import benchmark as harness


ARMS = ("projected", "zero", "extended_zero")
SNR_DB = (1.0, 2.0)
EXPECTED_GATES = {"bch-127-64": [32, 27, 31], "ccsds-128-64": [32, 29, 31]}
harness.ARMS = ARMS


def metrics(readings, ceiling_ns, internal_ns):
    result = harness.aggregate(readings)
    for arm, frames in readings.items():
        row = result["results"][arm]
        assert row["over_budget"] == sum(frame["cpu_ns"] > ceiling_ns for frame in frames)
        row["over_internal_deadline"] = sum(frame["cpu_ns"] > internal_ns for frame in frames)
        assert row["valid"] == row["frames"] == len(frames)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("raw", type=Path)
    args = parser.parse_args()
    protocol = json.loads((HERE / "protocol.json").read_text())
    assert protocol["gates"] == EXPECTED_GATES and protocol["snr_db"] == list(SNR_DB)
    assert protocol["frames_per_stream_per_snr"] == 512
    old = json.loads((FIRST_BUCKET / "receipt" / "seeds.json").read_text())
    previous_seeds = {seed for seeds in old.values() for seed in seeds}
    test_seeds = {seed for seeds in protocol["seeds"].values() for seed in seeds}
    assert len(test_seeds) == 16 and test_seeds.isdisjoint(previous_seeds)
    result = {"protocol": protocol, "fixtures": {}}
    with gzip.open(args.raw, "wt", compresslevel=3) as raw:
        for name, gates in protocol["gates"].items():
            code = systematic_code(FIRST_BUCKET / (name + ".json"))
            seeds = protocol["seeds"][name]
            assert len(seeds) == 8
            batches = harness.batches(args.binary.resolve(), code, seeds, 512, gates)
            by_snr = {snr: {arm: [] for arm in ARMS} for snr in SNR_DB}
            observations = []
            for (seed, index), (summary, _, rows) in zip(
                    ((base_seed, index) for base_seed in seeds for index in range(len(SNR_DB))),
                    batches, strict=True):
                snr = SNR_DB[index]
                assert summary["snr_db"] == snr and summary["budget_ns"] == protocol["ceiling_ns"]
                digest = summary["observation_sha256"]
                observations.append(dict(seed=(seed << 8) | index, snr_db=snr, sha256=digest))
                print(json.dumps({"name": name, "observation": observations[-1], "metrics": rows}), file=raw)
                for arm, frames in rows.items():
                    by_snr[snr][arm].extend(frames)
            assert len({obs["sha256"] for obs in observations}) == 16
            assert all(len(frames) == 4096 for arms in by_snr.values() for frames in arms.values())
            combined = {arm: [frame for snr in SNR_DB for frame in by_snr[snr][arm]] for arm in ARMS}
            aggregate = lambda rows: metrics(rows, protocol["ceiling_ns"], protocol["projected_internal_ns"])
            result["fixtures"][name] = {
                "observation_batches": observations,
                "aggregate": aggregate(combined),
                "by_snr": {str(snr): aggregate(rows) for snr, rows in by_snr.items()},
            }
            print(name, "complete", [(arm, val["frame_error"], val["cpu_ns"])
                                    for arm, val in result["fixtures"][name]["aggregate"]["results"].items()], flush=True)
    with args.output.open("x") as stream:
        json.dump(result, stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    main()
