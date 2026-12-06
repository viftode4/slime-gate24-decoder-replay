"""Classify known better transmitted words without rerunning the searches."""
from collections import Counter
import gzip
import hashlib
import json
from pathlib import Path
import subprocess
import sys

from run import BASE, NAMES, observations, systematic_code


def classify(binary, receipts):
    codes = {name: systematic_code(BASE / (name + ".json")) for name in NAMES}
    order = {name: Counter() for name in NAMES}
    triples = {name: Counter() for name in NAMES}
    streams = Counter()
    with gzip.open(receipts, "rt") as source:
        for line in source:
            panel = json.loads(line)
            name = panel["panel"]
            if name not in codes:
                continue
            streams[name] += 1
            header, samples = observations(codes[name], panel["seed"], panel["snr_db"], panel["frames"])
            data = "\n".join(f"{sent:x} " + " ".join(map(str, llrs)) for sent, llrs in samples)
            assert hashlib.sha256(data.encode()).hexdigest() == panel["observation_sha256"]
            result = subprocess.run(
                [str(binary.resolve())], input="\n".join([*header, data, ""]),
                text=True, capture_output=True, check=True,
            )
            for line, row in zip(result.stdout.splitlines(), panel["per_frame"], strict=True):
                degree, rank_sum, residual, cost = map(int, line.split(","))
                assert cost == row["truth_objective"]
                if row["projected_fe"] and cost < row["projected_objective"]:
                    order[name][degree] += 1
                    if degree == 3:
                        triples[name][f"residual={residual},sum_over_72={rank_sum > 72}"] += 1
    assert streams == dict.fromkeys(NAMES, 8)
    return {name: {"degree": order[name], "triples": triples[name]} for name in NAMES}


if __name__ == "__main__":
    print(json.dumps(classify(*map(Path, sys.argv[1:])), indent=2, sort_keys=True))
