"""Paired UCup endpoint replay with one common reconstructed PAM selector."""

from collections import Counter
import itertools
import json
from pathlib import Path
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from repair import bit_indices, pam_delta, symbol_flips, word

CASES = (
    "samples/01", "samples/10", "samples/19", "samples/34",
    "holdout-large/seed7301", "holdout-large/seed7303",
)


def run(binary, path, *args):
    with path.open("rb") as stream:
        return subprocess.check_output([binary, *args], stdin=stream, text=True)


def evaluate(archive, case):
    path = (archive / case).with_suffix(".in")
    with path.open() as stream, path.with_suffix(".a").open() as labels:
        n, k, frames, snr = stream.readline().split()
        n, k, frames = map(int, (n, k, frames))
        scale = .1 * 10 ** (.1 * float(snr))
        mask = (1 << k) - 1
        moves = [1 << i for i in range(k)]
        for row in range(n - k):
            neighbors = list(map(int, stream.readline().split()))
            assert len(neighbors) == n and word(neighbors[k:]) == 1 << row
            for i, bit in enumerate(neighbors[:k]):
                if bit:
                    moves[i] |= 1 << (k + row)

        def encode(info):
            encoded = 0
            for bit in bit_indices(info):
                encoded ^= moves[bit]
            return encoded

        votes = iter(run(str(archive / "trace"), path, "0", str(frames)).split())
        rows = iter(run("./pair-bp", path).splitlines())
        result = {name: Counter() for name in ("vote", "scalar", "joint", "paired")}
        for frame in range(frames):
            llrs = list(map(float, stream.readline().split()))
            truth = word(map(int, labels.readline().split()))
            vote_bits = list(itertools.islice(votes, n))
            assert len(llrs) == len(vote_bits) == n
            vote = word(map(int, vote_bits))
            assert all(value == encode(value & mask) for value in (truth, vote))
            before = (vote ^ truth) & mask
            result["vote"].update(frames=1, fe=bool(before), bits=before.bit_count())
            result["vote"]["wrong_within_3"] += 0 < before.bit_count() <= 3
            delta, _ = pam_delta(vote, llrs, scale)
            decoded = {}
            reached = {}
            for expected in (frame % 2, 1 - frame % 2):
                mode, cost, *samples = next(rows).split()
                mode = int(mode)
                assert mode == expected and len(samples) == 6
                raw = [int(value) for value in samples[::2]]
                start = time.process_time_ns()
                words = [encode(word(map(int, bits))) for bits in samples[1::2]
                         if len(bits) == k and set(bits) <= {"0", "1"}]
                assert len(words) == 3
                best, minimum = vote, -1.0
                for candidate in dict.fromkeys(words):
                    distance = sum(delta[symbol][flip] for symbol, flip
                                   in symbol_flips(candidate ^ vote))
                    if distance < minimum:
                        best, minimum = candidate, distance
                selection = time.process_time_ns() - start
                name = ("scalar", "joint")[mode]
                wrong = (best ^ truth) & mask
                reach = min(((candidate ^ truth) & mask).bit_count() for candidate in words)
                reached[name] = reach
                decoded[name] = bool(wrong)
                result[name].update(
                    fe=bool(wrong), bits=wrong.bit_count(), changed=best != vote,
                    rescued=bool(before) and not wrong, regressions=not before and bool(wrong),
                    candidate_cpu_ns=int(cost), selector_cpu_ns=selection,
                    raw_valid_frames=0 in raw, distinct_candidates=len(set(words)),
                    truth_in_candidates=reach == 0,
                    wrong_vote_truth_reached=bool(before) and reach == 0,
                    wrong_vote_within_3=bool(before) and reach <= 3,
                )
            scalar, joint = decoded["scalar"], decoded["joint"]
            result["paired"].update(
                joint_only_correct=scalar and not joint,
                scalar_only_correct=joint and not scalar,
                wrong_vote_joint_only_reach=bool(before) and reached["joint"] == 0 < reached["scalar"],
                wrong_vote_scalar_only_reach=bool(before) and reached["scalar"] == 0 < reached["joint"],
            )
        assert next(votes, None) is None and next(rows, None) is None
        return dict(result)


def main():
    archive = Path(sys.argv[1]).resolve()
    results = {case: evaluate(archive, case) for case in CASES}
    aggregates = {}
    for split, cases in (("public", CASES[:4]), ("generated", CASES[4:]), ("all", CASES)):
        arms = {arm: Counter() for arm in results[cases[0]]}
        for case in cases:
            for arm, metrics in results[case].items():
                arms[arm].update(metrics)
        aggregates[split] = arms
    print(json.dumps({"cases": results, "aggregate": aggregates}, indent=2))


if __name__ == "__main__":
    main()
