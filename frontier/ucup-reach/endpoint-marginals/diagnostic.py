"""Evaluate one-shot bitwise aggregation of QAIA terminal words."""

from collections import Counter
import json
import math
from pathlib import Path
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from repair import bit_indices, evaluate, pam_delta, symbol_flips

CASES = (
    "samples/01", "samples/10", "samples/19", "samples/34",
    "holdout-large/seed7301", "holdout-large/seed7303",
)
TEMPERATURES = (1, 4, 16)


def measure(vote, trajectories, llrs, truth, moves, scale, multi_center=False, soft_centers=None):
    k = len(moves)
    mask = (1 << k) - 1
    original = ((vote ^ truth) & mask).bit_count()

    def encode(info):
        full = 0
        for bit in bit_indices(info):
            full ^= moves[bit]
        return full

    t0 = time.process_time_ns()
    delta, _ = pam_delta(vote, llrs, scale)

    def cost(full):
        return sum(delta[symbol][flip] for symbol, flip in symbol_flips(full ^ vote))

    infos = list(dict.fromkeys((vote & mask, *trajectories)))
    costs = [cost(encode(info)) for info in infos]
    true_delta = cost(truth)
    prep = time.process_time_ns() - t0
    best = min(range(len(costs)), key=costs.__getitem__)
    word = infos[best] if costs[best] < -1 else infos[0]

    def outcome(info, started):
        return ((info ^ truth) & mask).bit_count(), (truth & mask) in infos, info != (vote & mask), time.process_time_ns() - started

    outcomes = {"rank": outcome(word, time.process_time_ns())}
    for gap_scale in TEMPERATURES:
        started = time.process_time_ns()
        weights = [math.exp((costs[best] - value) / gap_scale) for value in costs]
        half = sum(weights) * .5
        margins = [0.] * k
        for info, weight in zip(infos, weights):
            for bit in bit_indices(info):
                margins[bit] += weight
        info = 0
        for bit, mass in enumerate(margins):
            if mass > half or (mass == half and (vote >> bit) & 1):
                info |= 1 << bit
        outcomes[f"marginal_{gap_scale}"] = outcome(info, started)
    return outcomes, prep, true_delta, original, False, {}


def main():
    archive = Path(sys.argv[1]).resolve()
    cases = {case: evaluate((archive / case).with_suffix(".in"), str(archive / "trace"),
                            measure=measure) for case in CASES}
    splits = {}
    for split, keys in (("public", CASES[:4]), ("generated", CASES[4:]), ("all", CASES)):
        arms = {}
        for case in keys:
            for name, result in cases[case]["shortlist"].items():
                arms.setdefault(name, Counter()).update(result)
            arms.setdefault("vote", Counter()).update(cases[case]["common"])
        splits[split] = arms
    print(json.dumps({"cases": cases, "splits": splits}, indent=2))


if __name__ == "__main__":
    main()
