"""Fresh paired quantized-AWGN ML certification audit."""

import argparse
import csv
import gzip
import hashlib
import json
import math
from pathlib import Path
import random
import subprocess
import sys


HERE = Path(__file__).resolve().parent
BASE = HERE.parent / "gcd-fixed"
sys.path.insert(0, str(BASE / "bp-osd" / "stronger"))
from evaluate import SCALE, development_codes, systematic_code
from replay import bits, xor_images


NAMES = ("bch-127-64", "ccsds-128-64")
SNR_DB = (1.0, 2.0)
FRAMES = 128
CONTROL_FRAMES = 32


def observations(code, seed, snr, frames):
    n, checks, generator, information = code
    rng = random.Random(seed)
    sigma = (2 * len(generator) / n * 10 ** (snr / 10)) ** -0.5
    header = [f"{n} {len(checks)} {frames} 255000 {information:x} {2 / (SCALE * sigma**2):.17g}",
              " ".join(f"{row:x}" for row in checks)]
    samples = []
    for _ in range(frames):
        sent = xor_images(rng.getrandbits(len(generator)), generator)
        llrs = [round(SCALE * rng.gauss(-1 if sent & (1 << bit) else 1, sigma))
                for bit in range(n)]
        samples.append((sent, llrs))
    return header, samples


def enumerate_optimum(code, llrs):
    words = [0]
    for move in code[2]:
        words += [word ^ move for word in words]
    hard = sum((x < 0) << bit for bit, x in enumerate(llrs))
    return min(sum(abs(llrs[bit]) for bit in bits(word ^ hard)) for word in words)


def replay(binary, code, seed, snr, frames, exact=False):
    header, samples = observations(code, seed, snr, frames)
    data = "\n".join(f"{sent:x} " + " ".join(map(str, llrs)) for sent, llrs in samples)
    process = subprocess.run([binary], input="\n".join([*header, data, ""]), text=True,
                             stdout=subprocess.PIPE, check=True)
    records = [{k: int(v) for k, v in row.items()}
               for row in csv.DictReader(process.stdout.splitlines())]
    assert len(records) == frames and all(row["valid"] for row in records)
    for row, (_, llrs) in zip(records, samples, strict=True):
        candidate = row["projected_objective"]
        exact_incumbent = row["gcd_objective"]
        assert row["unseen_bound"] <= exact_incumbent <= candidate
        assert not row["certified_lower"] or row["certified"]
        if row["certified"]:
            assert row["unseen_bound"] == exact_incumbent <= row["truth_objective"]
        else:
            assert row["unseen_bound"] < exact_incumbent and row["gcd_work"] == 524288
        if exact:
            assert row["certified"] and exact_incumbent == enumerate_optimum(code, llrs), row
    return {"seed": seed, "snr_db": snr, "frames": frames,
            "observation_sha256": hashlib.sha256(data.encode()).hexdigest(),
            "summary": summarize(records), "per_frame": records}


def summarize(rows):
    results = {key: sum(r[key] for r in rows) for key in (
        "valid", "certified_lower", "certified", "osd2_complete", "projected_fe", "gcd_fe",
        "projected_info_errors", "gcd_info_errors", "projected_bit_errors", "gcd_bit_errors",
        "projected_work", "gcd_work", "projected_cpu_ns", "gcd_search_cpu_ns")}
    results["frames"] = len(rows)
    for column in ("projected_cpu_ns", "gcd_search_cpu_ns"):
        costs = sorted(r[column] for r in rows)
        results[f"{column}_p95"] = costs[math.ceil(0.95 * len(costs)) - 1]
        results[f"{column}_max"] = costs[-1]
    results["uncertified"] = len(rows) - results["certified"]
    tests = {
        "certified_objective_recoveries": lambda r: r["certified"] and r["gcd_objective"] < r["projected_objective"],
        "uncertified_objective_recoveries": lambda r: not r["certified"] and r["gcd_objective"] < r["projected_objective"],
        "certified_gcd_only_correct": lambda r: r["certified"] and r["projected_fe"] and not r["gcd_fe"],
        "certified_projected_only_correct": lambda r: r["certified"] and not r["projected_fe"] and r["gcd_fe"],
        "uncertified_gcd_only_correct": lambda r: not r["certified"] and r["projected_fe"] and not r["gcd_fe"],
        "uncertified_projected_only_correct": lambda r: not r["certified"] and not r["projected_fe"] and r["gcd_fe"],
        "projected_fe_with_truth_preferred": lambda r: r["projected_fe"] and r["truth_objective"] < r["projected_objective"],
        "projected_fe_certified_gcd_preferred": lambda r: r["projected_fe"] and r["certified"] and r["gcd_objective"] < r["projected_objective"],
        "projected_fe_certified_projected_ml": lambda r: r["projected_fe"] and r["certified"] and r["gcd_objective"] == r["projected_objective"],
        "projected_fe_certified_truth_is_ml": lambda r: r["projected_fe"] and r["certified"] and r["truth_objective"] == r["gcd_objective"],
        "projected_fe_certified_truth_not_ml": lambda r: r["projected_fe"] and r["certified"] and r["truth_objective"] > r["gcd_objective"],
        "projected_fe_uncertified": lambda r: r["projected_fe"] and not r["certified"],
    }
    results.update({name: sum(bool(test(r)) for r in rows) for name, test in tests.items()})
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("seeds", type=Path)
    parser.add_argument("result", type=Path)
    parser.add_argument("raw", type=Path)
    args = parser.parse_args()
    binary = args.binary.resolve()
    seeds = json.loads(args.seeds.read_text())
    combined_seeds = [seed for seed_set in seeds.values() for seed in seed_set]
    assert len(combined_seeds) == 8 and len(set(combined_seeds)) == 8 and tuple(seeds) == NAMES
    output = {"controls": {}, "fixtures": {}}
    with gzip.open(args.raw, "wt", compresslevel=3) as raw:
        for index, (tag, code) in enumerate(development_codes(True)):
            for snr_i, snr in enumerate(SNR_DB):
                panel = replay(binary, code, 766406214 + index * 2 + snr_i,
                               snr, CONTROL_FRAMES, exact=True)
                name = f"control-{tag}-{snr:g}dB"
                print(json.dumps({"panel": name, **panel}), file=raw)
                del panel["per_frame"]
                output["controls"][name] = panel
                print(name, "passed", flush=True)
        for name in NAMES:
            code = systematic_code(BASE / (name + ".json"))
            rows = {snr: [] for snr in SNR_DB}
            streams = []
            for snr_i, snr in enumerate(SNR_DB):
                for seed in seeds[name]:
                    effective_seed = (seed << 8) | snr_i
                    panel = replay(binary, code, effective_seed, snr, FRAMES)
                    rows[snr].extend(panel["per_frame"])
                    print(json.dumps({"panel": name, **panel}), file=raw)
                    del panel["per_frame"]
                    streams.append(panel)
                    s = panel["summary"]
                    print(name, snr, "certified", s["certified"], "gcd FE", s["gcd_fe"],
                          "projected FE", s["projected_fe"], flush=True)
            output["fixtures"][name] = {
                "streams": streams,
                "by_snr": {str(snr): summarize(frame_rows) for snr, frame_rows in rows.items()},
                "aggregate": summarize([row for frame_rows in rows.values() for row in frame_rows]),
            }
            args.result.write_text(json.dumps(output, indent=2) + "\n")


if __name__ == "__main__":
    main()
