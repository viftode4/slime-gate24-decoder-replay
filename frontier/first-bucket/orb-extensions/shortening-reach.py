"""Locate the transmitted word in the frozen UCI shortening search space."""

import argparse
from collections import Counter
import gzip
import importlib.util
from itertools import combinations
import json
from pathlib import Path

# The frozen UCI harness imports its own neighboring module named benchmark.
spec = importlib.util.spec_from_file_location("orb_runner", Path(__file__).with_name("benchmark.py"))
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)


def systematic_basis(columns, llrs, fixed_zero, hard):
    order = sorted(range(len(llrs)), key=lambda i: 0 if fixed_zero >> i & 1 else abs(llrs[i]))
    pivots = {}
    free = []
    moves = []
    target = 0
    for pos in order:
        syndrome = columns[pos]
        if hard >> pos & 1:
            target ^= syndrome
        move = 1 << pos
        while syndrome and syndrome.bit_length() in pivots:
            image, preimage = pivots[syndrome.bit_length()]
            syndrome ^= image
            move ^= preimage
        if syndrome:
            pivots[syndrome.bit_length()] = (syndrome, move)
        else:
            free.append(pos)
            moves.append(move)
    center = 0
    while target:
        image, preimage = pivots[target.bit_length()]
        target ^= image
        center ^= preimage
    return free, moves, center


def channel_cost(correction, weights):
    cost = 0
    while correction:
        bit = correction & -correction
        cost += weights[bit.bit_length() - 1]
        correction ^= bit
    return cost


def triple_gate(center, moves, llrs, scale, incumbent, elapsed_ns):
    weights = list(map(abs, llrs))
    zero_cost = channel_cost(center, weights)
    if zero_cost * scale <= 14:
        assert incumbent == zero_cost
        return "order_zero_gate", None
    two_cost = min(zero_cost, min(channel_cost(center ^ move, weights) for move in moves),
                   min(channel_cost(center ^ first ^ second, weights)
                       for first, second in combinations(moves, 2)))
    scaled = two_cost * scale
    # The measured CPU includes the same amortized charge as the arm deadline.
    # A below-deadline return rules out an outer timeout during order two.
    outer_timeout_possible = elapsed_ns >= 255000
    if scaled <= 32 and incumbent == two_cost:
        return ("order_two_gate_or_outer_timeout" if outer_timeout_possible else "order_two_gate"), scaled
    if incumbent > two_cost:
        return "order_two_incomplete", scaled
    if incumbent < two_cost:
        return "triple_started_and_improved", scaled
    return ("triple_eligible_outer_timeout_possible" if outer_timeout_possible else "triple_local_cap"), scaled


def diagnose(raw):
    command, _, _, _, snrs, _, seeds, expected, generate, _ = runner.case("shortened", Path.cwd())
    fixed_zero = int(command[1], 16)
    costs, order, triples, cheaper_by_snr = (Counter() for _ in range(4))
    triple_stops = Counter()
    admitted_by_gate = dict.fromkeys((16, 24, 32), 0)
    paired_arms = ("hybrid", "gcd", "soft_dai")
    cheaper_arm = 0
    batches = runner.streams(snrs, seeds, 512, generate)
    for record, (snr, seed, sha256, stream) in zip(map(json.loads, raw), batches, strict=True):
        assert record["observation"] == dict(snr=snr, seed=seed, sha256=sha256)
        assert sha256 == expected[seed]
        header, checks, *lines = stream.splitlines()
        scale = float(header.split()[-1])
        rows = [int(token, 16) for token in checks.split()]
        columns = [sum((row >> pos & 1) << index for index, row in enumerate(rows)) for pos in range(128)]
        samples = record["samples"]
        assert len(samples["projected"]) == len(lines) == 512
        for index, line in enumerate(lines):
            sent, *tokens = line.split()
            word = int(sent, 16)
            llrs = list(map(int, tokens))
            hard = sum((llr < 0) << pos for pos, llr in enumerate(llrs))
            correction = word ^ hard
            assert correction & fixed_zero == 0
            cost = sum(abs(llr) for pos, llr in enumerate(llrs) if correction >> pos & 1)
            sample = samples["projected"][index]
            incumbent = sample["objective"]
            if not sample["frame_error"]:
                assert cost == incumbent
                continue
            cheaper_arm += any(samples[arm][index]["objective"] < incumbent for arm in paired_arms)
            if cost > incumbent:
                costs["dearer"] += 1
            elif cost == incumbent:
                costs["tied"] += 1
            else:
                costs["cheaper"] += 1
                cheaper_by_snr[snr] += 1
                free, moves, center = systematic_basis(columns, llrs, fixed_zero, hard)
                assert len(free) == 64 and not any(fixed_zero >> pos & 1 for pos in free)
                assert all((word & row).bit_count() % 2 == 0 for row in rows)
                ranks = [rank for rank, pos in enumerate(free, start=1) if correction >> pos & 1]
                order[len(ranks)] += 1
                if len(ranks) == 3:
                    triples[sum(ranks)] += 1
                    state, scaled_cost = triple_gate(center, moves, llrs, scale, incumbent, sample["cpu_ns"])
                    triple_stops[state] += 1
                    if scaled_cost is not None:
                        for gate in admitted_by_gate:
                            admitted_by_gate[gate] += scaled_cost > gate
    return dict(transmitted_cost=costs, cheaper_by_snr=cheaper_by_snr, cheaper_by_order=sorted(order.items()),
                cheaper_order_three_rank_sum_at_most_32=sum(v for rank, v in triples.items() if rank <= 32),
                another_arm_had_lower_cost=cheaper_arm, order_three_search_state=triple_stops,
                order_three_admitted_by_gate=admitted_by_gate)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("frames", type=Path, help="frozen shortening frames.jsonl.gz")
    args = parser.parse_args()
    with gzip.open(args.frames, "rt") as raw:
        print(json.dumps(diagnose(raw), indent=2))
