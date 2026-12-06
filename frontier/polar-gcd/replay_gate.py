"""Compare the frozen escalation gate with accelerated SCL on paired observations."""
import argparse
import hashlib
import itertools
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).parent / "bp-osd" / "stronger"))
from evaluate import p95, run
from polar_dev import polar_code

ARMS = ("seeded", "scl4", "selective", "list_only", "fast4", "multibit4", "selective_fast", "gcd4", "shared_gcd4")
# Cost/gap pairs in thousandths of a natural LLR. Previously frozen on 8192 frames.
OPTIONS = (24000, 2000, 0, 20000, 8000, 0)


def exact_controls(binary):
    cases = (
        ("rate1", 8, (4, 5, 6, 7), ("fast4", "multibit4", "gcd4", "shared_gcd4")),
        ("spc", 8, tuple(range(1, 8)), ("fast4", "multibit4", "gcd4", "shared_gcd4")),
        ("generic", 8, (1, 3, 5, 7), ("multibit4", "gcd4", "shared_gcd4")),
        ("generic16", 16, (3, 5, 7, 9, 10, 11, 13, 14, 15), ("gcd4", "shared_gcd4")),
    )
    receipt = {}
    for kind, n, allowed, required in cases:
        frozen = sorted(set(range(n)) - set(allowed))
        checks = [sum(1 << x for x in range(n) if x & i == i) for i in frozen]
        words = [sum(1 << x for x in range(n) if x & i == x) for i in allowed]
        code = n, checks, words, 0
        receipt[kind] = []
        for seed, snr in itertools.product((14178, 65488), (0., 2.)):
            summary, _, metrics = run(binary, code, seed, snr, 128, 500_000, True,
                                      frontier=OPTIONS, exact_arms=required)
            if any(not row["certified"] for arm in required for row in metrics[arm]):
                raise ValueError(f"{kind}: a required full-list control failed to finish")
            receipt[kind].append(summary["observation_sha256"])
    return receipt


def collect(binary, seeds, frames):
    code = polar_code()
    samples = {arm: [] for arm in ARMS}
    by_snr = {snr: {arm: [] for arm in ARMS} for snr in (1., 2.)}
    digests = []
    for seed, (index, snr) in itertools.product(seeds, enumerate((1., 2.))):
        result, _, metrics = run(binary, code, (seed << 8) | index, snr, frames,
                                 500_000, False, frontier=OPTIONS)
        digests.append(result["observation_sha256"])
        for arm, rows in metrics.items():
            samples[arm].extend(rows)
            by_snr[snr][arm].extend(rows)
    if len(set(digests)) != len(digests):
        raise ValueError("duplicate observation batches")
    return samples, by_snr, digests


def summarize(samples):
    results = {}
    selected = ("valid", "frame_error", "info_errors", "bit_errors", "escalated")
    for arm, rows in samples.items():
        times = [r["cpu_ns"] for r in rows]
        results[arm] = {key: sum(row[key] for row in rows) for key in selected}
        results[arm].update(frames=len(rows), cpu_ns=sum(times), p95_cpu_ns=p95(times),
                            max_cpu_ns=max(times), over_budget=sum(value > 500_000 for value in times))
    contrasts = {}
    for left, right in (("selective", "scl4"), ("selective", "fast4"),
                        ("selective", "multibit4"), ("fast4", "scl4"),
                        ("multibit4", "fast4"), ("list_only", "selective"),
                        ("selective_fast", "fast4"), ("selective_fast", "multibit4"),
                        ("selective", "gcd4"), ("gcd4", "multibit4"), ("gcd4", "fast4"),
                        ("shared_gcd4", "gcd4"), ("selective", "shared_gcd4"),
                        ("shared_gcd4", "multibit4")):
        wins = losses = 0
        for a, b in zip(samples[left], samples[right], strict=True):
            diff = b["frame_error"] - a["frame_error"]
            wins += diff == 1
            losses += diff == -1
        total = wins + losses
        p = min(1., 2 * sum(math.comb(total, i) for i in range(min(wins, losses) + 1)) / (1 << total))
        contrasts[f"{left}/{right}"] = dict(left_only=wins, right_only=losses, p=p)
    return dict(results=results, paired=contrasts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("seeds", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--expected", type=Path)
    args = parser.parse_args()
    binary = args.binary.resolve()
    raw = args.seeds.read_bytes()
    seeds = json.loads(raw)
    if (not isinstance(seeds, list) or not seeds or
            any(type(n) is not int or not 0 <= n < 2**128 for n in seeds) or len(set(seeds)) != len(seeds)):
        raise ValueError("pass a nonempty JSON array of unique unsigned 128-bit seed integers")
    controls = exact_controls(binary)
    aggregate, by_snr, digests = collect(binary, seeds, 1024)
    if args.expected and digests != json.loads(args.expected.read_text())["digests"]:
        raise ValueError("held-out observations differ from expected")
    result = summarize(aggregate)
    result.update(digests=digests, seed_sha256=hashlib.sha256(raw).hexdigest(),
                  manifest_sha256=hashlib.sha256(Path("SHA256SUMS").read_bytes()).hexdigest(),
                  controls=controls, options=OPTIONS,
                  by_snr={str(snr): summarize(rows) for snr, rows in by_snr.items()})
    with args.output.open("x") as stream:
        json.dump(result, stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    main()
