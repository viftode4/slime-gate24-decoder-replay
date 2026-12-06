#!/usr/bin/env python3
"""Screen an admissible soft syndrome-search bound on paired synthetic frames."""
import argparse
from itertools import combinations
import json
import math
import random
import time


def bits(mask):
    while mask:
        bit = mask & -mask
        yield bit.bit_length() - 1
        mask ^= bit


def parity(mask):
    return mask.bit_count() & 1


def xor_images(mask, columns):
    image = 0
    for i in bits(mask):
        image ^= columns[i]
    return image


def gallager(n, seed):
    rng = random.Random(seed)
    rows = []
    for _ in range(3):
        order = rng.sample(range(n), n)
        rows.extend(sum(1 << i for i in order[j:j + 6]) for j in range(0, n, 6))
    return rows


def basis(columns, order):
    pivots = {}
    kernel = []
    for i in order:
        image, mask = columns[i], 1 << i
        while image and image.bit_length() in pivots:
            row, combination = pivots[image.bit_length()]
            image ^= row
            mask ^= combination
        if image:
            pivots[image.bit_length()] = image, mask
        else:
            kernel.append(mask)
    return pivots, kernel


def solve(pivots, syndrome):
    mask = 0
    while syndrome:
        image, combination = pivots[syndrome.bit_length()]
        syndrome ^= image
        mask ^= combination
    return mask


def cost(mask, weights):
    return sum(weights[i] for i in bits(mask))


def min_sum(rows, channel, iterations=10):
    neighbors = [list(bits(row)) for row in rows]
    variable = [[channel[i] for i in row] for row in neighbors]
    for _ in range(iterations):
        messages = []
        posterior = list(channel)
        for row, values in zip(neighbors, variable):
            least, second = sorted(abs(x) for x in values)[:2]
            sign = math.prod(-1 if x < 0 else 1 for x in values)
            output = [
                0.8 * sign * (-1 if x < 0 else 1)
                * (second if abs(x) == least else least)
                for x in values
            ]
            messages.append(output)
            for i, message in zip(row, output):
                posterior[i] += message
        variable = [
            [posterior[i] - message for i, message in zip(row, output)]
            for row, output in zip(neighbors, messages)
        ]
    return posterior


def osd_setup(columns, hard, posterior):
    estimate = sum((x < 0) << i for i, x in enumerate(posterior))
    order = sorted(range(len(columns)), key=lambda i: abs(posterior[i]))
    pivots, kernel = basis(columns, order)
    center = hard ^ estimate ^ solve(pivots, xor_images(estimate, columns))
    return center, kernel


def osd(center, kernel, weights):
    candidates = [center]
    candidates.extend(center ^ move for move in kernel)
    candidates.extend(center ^ a ^ b for a, b in combinations(kernel[:12], 2))
    return min(candidates, key=lambda x: (cost(x, weights), x))


def row_checks(rows, redundant):
    pairs = [(row, 1 << j) for j, row in enumerate(rows)]
    if redundant:
        pairs.extend(
            (a ^ b, (1 << i) | (1 << j))
            for (i, a), (j, b) in combinations(enumerate(rows), 2)
            if a & b and a != b
        )
    return sorted(pairs, key=lambda check: (check[0].bit_count(), check[0]))


def lower_bound(checks, fixed, available, value, best, weights):
    residual = list(weights)
    branch = 0
    branch_priority = (-1, 0)
    for row, induced_syndrome in checks:
        if not parity(fixed & induced_syndrome):
            continue
        choices = row & available
        if not choices:
            return best, 0
        indices = list(bits(choices))
        priority = (min(weights[i] for i in indices), -len(indices))
        if priority > branch_priority:
            branch, branch_priority = choices, priority
        # An odd residual check requires at least one of its available bits.
        # Charge it only from the weight still unallocated on every such bit.
        charge = min(residual[i] for i in indices)
        value += charge
        if value >= best:
            return value, 0
        for i in indices:
            residual[i] -= charge
    return value, branch


def search(checks, columns, syndrome, weights, incumbent, limit):
    stack = [(syndrome, (1 << len(columns)) - 1, 0, 0)]
    best = cost(incumbent, weights)
    visited = 0
    while stack and visited < limit:
        remaining, available, correction, value = stack.pop()
        visited += 1
        if value >= best:
            continue
        if remaining == 0:
            best, incumbent = value, correction
            continue
        bound, branch = lower_bound(checks, remaining, available, value, best, weights)
        if bound >= best:
            continue
        assert branch
        children = []
        # Partition solutions by their first selected bit in this odd check.
        for i in sorted(bits(branch), key=weights.__getitem__):
            bit = 1 << i
            available ^= bit
            children.append((remaining ^ columns[i], available,
                             correction | bit, value + weights[i]))
        stack.extend(reversed(children))
    return incumbent, visited, not stack


def replay(n, frames, cap, seed, oracle=False):
    rng = random.Random(seed)
    rows = gallager(n, seed + 1)
    columns = [sum((1 << j) for j, row in enumerate(rows) if row & (1 << i))
               for i in range(n)]
    pivots, kernel = basis(columns, range(n))
    if oracle:
        codewords = [0]
        for move in kernel:
            codewords += [word ^ move for word in codewords]

    checks = {"original": row_checks(rows, False), "xor": row_checks(rows, True)}
    metrics = {name: dict(frame_errors=0, bit_errors=0, objective=0, cpu_ns=0,
                          nodes=0, certified=0, matched_oracle=0)
               for name in ("osd", *checks)}
    prep_ns = 0
    for _ in range(frames):
        sent = xor_images(rng.getrandbits(len(kernel)), kernel)
        sigma = 10 ** (-1.25 / 20)  # nominal half-rate Eb/N0 = 1.25 dB
        channel = [round(32 * rng.gauss(-1 if sent & (1 << i) else 1, sigma))
                   for i in range(n)]
        hard = sum((x < 0) << i for i, x in enumerate(channel))
        weights = list(map(abs, channel))
        syndrome = xor_images(hard, columns)
        start = time.process_time_ns()
        posterior = min_sum(rows, channel)
        center, moves = osd_setup(columns, hard, posterior)
        prep_ns += time.process_time_ns() - start

        candidates = {}
        start = time.process_time_ns()
        decoded = osd(center, moves, weights)
        candidates["osd"] = decoded, 0, False, time.process_time_ns() - start
        for name, check_set in checks.items():
            start = time.process_time_ns()
            answer, visited, certified = search(check_set, columns, syndrome, weights,
                                                center, cap)
            candidates[name] = answer, visited, certified, time.process_time_ns() - start

        if oracle:
            optimum = min(cost(hard ^ codeword, weights) for codeword in codewords)
        for name, (correction, nodes, certified, elapsed) in candidates.items():
            word = hard ^ correction
            assert xor_images(word, columns) == 0
            objective = cost(correction, weights)
            if oracle:
                assert objective >= optimum
                assert not certified or objective == optimum
            errors = (word ^ sent).bit_count()
            row = metrics[name]
            row["bit_errors"] += errors
            row["frame_errors"] += bool(errors)
            row["objective"] += objective
            row["cpu_ns"] += elapsed
            row["nodes"] += nodes
            row["certified"] += certified
            row["matched_oracle"] += bool(oracle and objective == optimum)
    for row in metrics.values():
        row["cpu_ns_including_common_setup"] = row["cpu_ns"] + prep_ns
        if not oracle:
            row["matched_oracle"] = None
    return dict(n=n, rank=len(pivots), frames=frames, node_cap=cap, seed=seed,
                original_checks=len(checks["original"]), xor_checks=len(checks["xor"]),
                exhaustive_oracle=oracle, metrics=metrics)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--full", action="store_true", help="run the larger paired screen")
    args = parser.parse_args()
    if args.full:
        for seed in (7711, 7712, 7713, 7714):
            print(json.dumps(replay(48, 96, 512, seed)), flush=True)
    else:
        print(json.dumps(replay(24, 24, 512, 7710, oracle=True)), flush=True)
