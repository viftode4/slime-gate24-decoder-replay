"""Frozen wider-SNR comparison of low-value rescue search budgets."""
import argparse
import gzip
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "bp-osd" / "stronger"))
from evaluate import development_codes, run, systematic_code
sys.path.insert(0, str(HERE.parent.parent / "ranked-gcd"))
from benchmark import aggregate, write
import benchmark as shared

ARMS = ("projected", "extended_zero", "compact", "compact12")
GATES = (32, 31, 31, 31)
POINTS = (0.5, 1.0, 1.5, 2.0, 2.5, 3.0)
FRAMES = 512
MATRICES = ("bch-127-64", "ccsds-128-64")
shared.ARMS = ARMS


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("seeds", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    binary, output = args.binary.resolve(), args.output
    output.mkdir()
    seeds = json.loads(args.seeds.read_bytes())
    assert len({seed for items in seeds.values() for seed in items}) == 16
    data = {"points": POINTS, "gates": GATES, "frames_per_batch": FRAMES, "fixtures": {}}
    data["controls"] = {
        tag: [run(binary, code, seed, snr, 64, 500_000, True, frontier=GATES)[0]
              for seed, snr in [(818965, 0.5), (818966, 2.0)]]
        for tag, code in development_codes(True)
    }
    with gzip.open(output / "per-frame.jsonl.gz", "wt", compresslevel=3) as raw:
        for name in MATRICES:
            code = systematic_code(HERE / (name + ".json"))
            by_snr = {}
            totals = {arm: [] for arm in ARMS}
            hashes = {}
            for index, snr in enumerate(POINTS):
                samples = {arm: [] for arm in ARMS}
                digests = []
                for base in seeds[name]:
                    seed = base << 8 | index
                    summary, _, metrics = run(binary, code, seed, snr, FRAMES, 500_000, False, frontier=GATES)
                    digest = summary["observation_sha256"]
                    digests.append(digest)
                    print(json.dumps(dict(code=name, snr=snr, seed=seed, observation_sha256=digest, metrics=metrics)), file=raw)
                    for arm, frames in metrics.items():
                        samples[arm].extend(frames)
                assert len(set(digests)) == 8
                assert all(len(samples[arm]) == 4096 for arm in ARMS)
                by_snr[snr] = aggregate(samples)
                hashes[snr] = digests
                for arm, items in samples.items():
                    totals[arm].extend(items)
            assert len({digest for digests in hashes.values() for digest in digests}) == 48
            data["fixtures"][name] = dict(by_snr=by_snr, hashes=hashes, aggregate=aggregate(totals))
            print(name, [(arm, val["frame_error"], val["cpu_ns"]) for arm, val in data["fixtures"][name]["aggregate"]["results"].items()], flush=True)
    write(output / "result.json", data)


if __name__ == "__main__":
    main()
