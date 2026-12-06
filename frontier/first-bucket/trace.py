"""Replay the zero-residual witnesses with trace points in the frozen decoder."""
from collections import Counter
import gzip
import hashlib
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "ml-audit"))
from run import BASE, NAMES, observations, systematic_code


def instruments():
    source = (BASE / "bp-osd/stronger/projected.hpp").read_text()
    needles = {
        "const auto& free = basis.free_bits;": "entered = true;",
        "if (!visit(0, 0)) return;": "built = true;",
        "if (lower(correction) >= best.value) continue;": "if (correction == witness) encountered = true;",
        "++best.work;": "if (correction == witness) scored = true;",
    }
    for needle, statement in needles.items():
        assert source.count(needle) == 1
        source = source.replace(needle, f"{statement}\n    {needle}")
    return source


def replay(binary):
    outcomes = {name: Counter() for name in NAMES}
    codes = {name: systematic_code(BASE / (name + ".json")) for name in NAMES}
    with gzip.open(HERE.parent / "ml-audit/per-frame.jsonl.gz", "rt") as source:
        for record in map(json.loads, source):
            name = record["panel"]
            if name not in codes:
                continue
            header, samples = observations(codes[name], record["seed"], record["snr_db"], record["frames"])
            data = "\n".join(f"{word:x} " + " ".join(map(str, llrs)) for word, llrs in samples)
            assert hashlib.sha256(data.encode()).hexdigest() == record["observation_sha256"]
            selected = []
            for line, row in zip(data.splitlines(), record["per_frame"], strict=True):
                if row["projected_fe"] and row["truth_objective"] < row["projected_objective"]:
                    selected.append(line)
            if not selected:
                continue
            fields = header[0].split()
            fields[2] = str(len(selected))
            command = [" ".join(fields), header[1], *selected, ""]
            result = subprocess.run([str(binary.resolve())], input="\n".join(command),
                                    text=True, capture_output=True, check=True)
            outcomes[name].update(result.stdout.splitlines())
    return outcomes


if __name__ == "__main__":
    if sys.argv[1] == "--header":
        print(instruments())
    else:
        print(json.dumps(replay(Path(sys.argv[1])), indent=2, sort_keys=True))
