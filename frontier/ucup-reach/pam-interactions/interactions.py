"""Exact degree-three PAM repair by caching parity-character overlaps."""
import argparse
import heapq
import itertools
import json
from pathlib import Path
import time

from repair import (
    KEEP, PATTERNS, POOL, bit_indices, choose_pool, evaluate, pam_delta, symbol_flips,
)


def score_overlap(masks, weights):
    return sum(table[bit // 2] for mask, table in zip(masks, weights, strict=True)
               for bit in bit_indices(mask))


def search(vote, trajectories, llrs, truth, moves, scale, *, audit=False):
    delta, _ = pam_delta(vote, llrs, scale)
    target = vote ^ truth
    information = (1 << len(moves)) - 1
    original = (target & information).bit_count()

    def score(flip):
        return sum(delta[i][action] for i, action in symbol_flips(flip))

    start = time.process_time_ns()
    single_cost = [score(move) for move in moves]
    pool = choose_pool(vote, trajectories, single_cost)
    flips = [moves[i] for i in pool]
    singles = [single_cost[i] for i in pool]
    common_time = time.process_time_ns() - start
    patterns = PATTERNS

    def mask(pattern):
        result = 0
        for i in pattern:
            result ^= flips[i]
        return result

    def packing_result(choices, cost, start_time):
        best_value, best_flip, found = 0., 0, False
        for pattern in choices:
            flip = mask(pattern)
            value = cost(pattern, flip)
            if value < best_value:
                best_value, best_flip = value, flip
            found |= flip == target
        if best_value >= -1:
            best_flip = 0
        elapsed = time.process_time_ns() - start_time
        return best_flip, found, elapsed, best_value

    start = time.process_time_ns()
    rank_order = sorted(patterns, key=lambda p: (sum(p), len(p), p))[:KEEP]
    ranked = packing_result(rank_order, lambda p, flip: score(flip), start)
    direct = packing_result(patterns, lambda p, flip: score(flip), time.process_time_ns())

    start = time.process_time_ns()
    weights = tuple(zip(*(((d1 + d3 - d2) * .5, (d2 + d3 - d1) * .5,
                           (d1 + d2 - d3) * .5) for _, d1, d2, d3 in delta)))
    negative = tuple(tuple(min(0., w) for w in table) for table in weights)
    even = sum(1 << (2 * i) for i in range(len(delta)))
    characters = []
    for move in flips:
        sign, amplitude = move & even, (move >> 1) & even
        characters.append((sign, amplitude, sign ^ amplitude))
    pairs = {}
    for i, j in itertools.combinations(range(POOL), 2):
        overlap = tuple(a & b for a, b in zip(characters[i], characters[j], strict=True))
        pairs[i, j] = overlap, -2 * score_overlap(overlap, weights), score_overlap(overlap, negative)
    cache_time = time.process_time_ns() - start

    def approx(pattern):
        if len(pattern) == 1:
            return singles[pattern[0]]
        i, j = pattern[:2]
        value = singles[i] + singles[j] + pairs[i, j][1]
        if len(pattern) == 3:
            k = pattern[2]
            value += singles[k] + pairs[i, k][1] + pairs[j, k][1]
        return value

    def shortlist_result():
        start = time.process_time_ns()
        selected = heapq.nsmallest(KEEP, patterns, key=approx)
        return packing_result(selected, lambda p, flip: score(flip), start)

    start = time.process_time_ns()
    best_value, best_pattern, found = 0., (), False
    scored, pruned, zero_overlap = 0, 0, 0
    for pattern in patterns:
        value = approx(pattern)
        if len(pattern) == 3:
            i, j, k = pattern
            floor = 4 * max(pairs[i, j][2], pairs[i, k][2], pairs[j, k][2])
            # Leave margin for roundoff in the two equivalent score expressions.
            if value + floor > best_value + 1e-8:
                pruned += 1
                continue
            triple = tuple(a & b for a, b in zip(pairs[i, j][0], characters[k], strict=True))
            if any(triple):
                value += 4 * score_overlap(triple, weights)
            else:
                zero_overlap += 1
        scored += 1
        if value < best_value:
            best_value, best_pattern = value, pattern
        found |= mask(pattern) == target
    best_flip = mask(best_pattern) if best_value < -1 else 0
    bounded = best_flip, found, time.process_time_ns() - start, best_value

    if abs(bounded[3] - direct[3]) > 1e-8:
        raise AssertionError("bounded optimum differs from the direct objective")
    if abs(score(bounded[0]) - score(direct[0])) > 1e-8:
        raise AssertionError("selected bounded word differs in score")
    if audit:
        for pattern in patterns:
            exact = approx(pattern)
            if len(pattern) == 3:
                i, j, k = pattern
                triple = tuple(a & b for a, b in zip(pairs[i, j][0], characters[k], strict=True))
                exact += 4 * score_overlap(triple, weights)
            if abs(exact - score(mask(pattern))) > 1e-8:
                raise AssertionError(f"character expansion mismatch for {pattern}")

    result = {}
    for name, row in (("rank", ranked), ("pair64", shortlist_result()),
                      ("bounded", bounded), ("exhaustive", direct)):
        flip, found, used, _ = row
        count = ((target ^ flip) & information).bit_count()
        charge = cache_time if name in ("pair64", "bounded") else 0
        result[name] = count, found, bool(flip), used + charge
    pool_mask = sum(1 << j for j in pool)
    in_pool = original > 0 and not (target & information & ~pool_mask)
    extra = dict(bounded_candidates_scored=scored, bounded_candidates_pruned=pruned,
                 scored_triples_without_overlap=zero_overlap, cache_cpu_ns=cache_time)
    return result, common_time, score(target), original, in_pool, extra


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("decoder", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("inputs", nargs="+", type=Path)
    args = parser.parse_args()
    with args.output.open("x") as stream:
        result = {}
        for path in args.inputs:
            cases_seen = 0

            def measure(vote, trajectories, llrs, truth, moves, scale, *_):
                nonlocal cases_seen
                cases_seen += 1
                return search(vote, trajectories, llrs, truth, moves, scale, audit=cases_seen <= 4)

            result[str(path)] = evaluate(path, args.decoder.resolve(), measure=measure)
            print(path, result[str(path)], flush=True)
        json.dump(result, stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    main()
