"""Compare two bounded, parity-preserving refinements of the archived UCup vote."""
import argparse
from collections import Counter
import heapq
import itertools
import json
import math
from pathlib import Path
import resource
import struct
import subprocess
import time

POOL = 16
KEEP = 64
PATTERNS = tuple(pattern for degree in (1, 2, 3)
                 for pattern in itertools.combinations(range(POOL), degree))


def bit_indices(word):
    while word:
        low = word & -word
        yield low.bit_length() - 1
        word ^= low


def symbol_flips(word):
    while word:
        index = (word & -word).bit_length() - 1
        shift = index & ~1
        yield shift // 2, (word >> shift) & 3
        word &= ~(3 << shift)


def objective(y, symbol, scale):
    sign, amplitude = symbol & 1, (symbol >> 1) & 1
    level = (1 - 2 * sign) * (3 - 2 * amplitude)
    return scale * (level - y) ** 2


def decode_snr(llr, scale):
    bias = 8 * scale
    magnitude = math.acosh(0.5 * (math.exp(max(0, llr[1] + bias)) + 1))
    value = math.copysign(magnitude, llr[0])
    recovered = value + math.log1p(math.exp(value - bias)) - math.log1p(math.exp(-value - bias))
    if abs(recovered - llr[0]) > .03 + .003 * abs(llr[0]):
        raise ValueError("Gray PAM reconstruction mismatch")
    return value / (4 * scale)


def word(bits):
    return sum(value << index for index, value in enumerate(bits))


def trajectory_shortlist(centers, ranked_moves, vote_slots):
    shortlist = dict.fromkeys(ranked_moves[:vote_slots])
    for move in itertools.chain((0,), ranked_moves):
        for center in centers:
            flip = center ^ move
            if flip:
                shortlist[flip] = None
                if len(shortlist) == KEEP:
                    return shortlist
    raise AssertionError("trajectory shortlist underfilled")


class SoftProjection:
    def __init__(self, moves, length):
        self.moves = moves
        self.supports = [tuple(bit_indices(move)) for move in moves]
        containing = [set() for _ in range(length)]
        for position, support in enumerate(self.supports):
            for bit in support:
                containing[bit].add(position)
        self.neighbors = [sorted(set().union(*(containing[bit] for bit in support)))
                          for support in self.supports]

    def project(self, endpoint, encode):
        raw_info = word(int(value < 0) for value in endpoint[:len(self.moves)])
        center = encode(raw_info)
        # Positive signed confidence favors keeping the current coordinate.
        signs = [abs(value) for value in endpoint]
        raw = word(int(value < 0) for value in endpoint)
        for bit in bit_indices(raw ^ center):
            signs[bit] = -signs[bit]

        def move_cost(index):
            return sum(signs[bit] for bit in self.supports[index])

        costs = [move_cost(i) for i in range(len(self.moves))]
        queue = [(value, i) for i, value in enumerate(costs) if value < -1e-6]
        heapq.heapify(queue)
        steps = 0
        while queue and steps < 16:
            cost, index = heapq.heappop(queue)
            if cost != costs[index]:
                continue
            center ^= self.moves[index]
            for bit in self.supports[index]:
                signs[bit] = -signs[bit]
            for near in self.neighbors[index]:
                value = move_cost(near)
                costs[near] = value
                if value < -1e-6:
                    heapq.heappush(queue, (value, near))
            steps += 1
        return center, steps


def pam_delta(vote, llrs, scale):
    delta = []
    reliability = []
    observed = [decode_snr(llrs[i:i + 2], scale) for i in range(0, len(llrs), 2)]
    for symbol, y in enumerate(observed):
        base = (vote >> (2 * symbol)) & 3
        raw = [objective(y, base ^ action, scale) for action in range(4)]
        delta.append(tuple(value - raw[0] for value in raw))
        ranked = sorted(raw)
        reliability.append(ranked[1] - ranked[0])
    return delta, reliability


def choose_pool(vote, trajectories, single_cost):
    by_delta = sorted(range(len(single_cost)), key=lambda i: single_cost[i])
    by_disagreement = sorted(range(len(single_cost)), key=lambda i: (
        -sum((alternative ^ vote) >> i & 1 for alternative in trajectories), single_cost[i]))
    return list(dict.fromkeys(by_delta[:8] + by_disagreement[:8] + by_delta))[:POOL]


def search(vote, trajectories, llrs, truth, moves, scale, multi_center=False,
           projected_centers=None):
    errors = vote ^ truth
    delta, reliability = pam_delta(vote, llrs, scale)

    def score(flip):
        return sum(delta[i][action] for i, action in symbol_flips(flip))

    start = time.process_time_ns()
    single_cost = [score(move) for move in moves]
    pool = choose_pool(vote, trajectories, single_cost)
    projection = sorted(range(len(delta)), key=reliability.__getitem__, reverse=True)[:12]
    compact = [sum(((moves[i] >> (2 * j)) & 3) << (2 * p)
                   for p, j in enumerate(projection)) for i in pool]
    def rank(pattern):
        return sum(pattern)
    def project(pattern):
        mask = 0
        for position in pattern:
            mask ^= compact[position]
        return sum(delta[projection[i]][action] for i, action in symbol_flips(mask))
    order = sorted(PATTERNS, key=lambda p: (rank(p), len(p), p))[:KEEP]
    compact_order = sorted(PATTERNS, key=lambda p: (project(p), rank(p), len(p), p))[:KEEP]
    def pattern_mask(pattern):
        mask = 0
        for index in pattern:
            mask ^= moves[pool[index]]
        return mask

    ranked_moves = [pattern_mask(pattern) for pattern in order]
    shortlists = {"rank": ranked_moves,
                  "projected": [pattern_mask(pattern) for pattern in compact_order]}
    k = len(moves)
    information = (1 << k) - 1
    original = (errors & information).bit_count()
    pool_mask = sum(1 << i for i in pool)

    def within_pool(offset):
        bits = offset & information
        return bits.bit_count() <= 3 and bits & ~pool_mask == 0

    reach = {}
    if multi_center:
        center_infos = list(dict.fromkeys([0] + [
            alternate ^ (vote & information) for alternate in trajectories
        ]))
        centers = []
        for center_info in center_infos:
            center = 0
            for index in bit_indices(center_info):
                center ^= moves[index]
            centers.append(center)
        shortlists["trajectory_even"] = trajectory_shortlist(centers, ranked_moves, 0)
        shortlists["trajectory_half_vote"] = trajectory_shortlist(centers, ranked_moves, KEEP // 2)
        reach = dict(distinct_alternatives=len(centers) - 1,
                     truth_in_any_center_degree3=bool(original) and any(
                         ((errors ^ center) & information).bit_count() <= 3 for center in centers),
                     truth_in_any_center_pool=bool(original) and any(
                         within_pool(errors ^ center) for center in centers))
        if projected_centers is not None:
            soft_centers = list(dict.fromkeys([0] + [center ^ vote for center in projected_centers]))
            shortlists["soft_even"] = trajectory_shortlist(soft_centers, ranked_moves, 0)
            shortlists["soft_half_vote"] = trajectory_shortlist(soft_centers, ranked_moves, KEEP // 2)
            reach.update(soft_distinct_alternatives=len(soft_centers) - 1,
                         truth_in_any_soft_degree3=bool(original) and any(
                             ((errors ^ center) & information).bit_count() <= 3 for center in soft_centers),
                         truth_in_any_soft_pool=bool(original) and any(
                             within_pool(errors ^ center) for center in soft_centers))

    pre_cpu = time.process_time_ns() - start
    outcomes = {}
    for name, shortlist in shortlists.items():
        assert len(set(shortlist)) == len(shortlist) == KEEP
        start = time.process_time_ns()
        best_score, best_flip = 0., 0
        found = False
        for flip in shortlist:
            value = score(flip)
            if value < best_score:
                best_score, best_flip = value, flip
            found |= flip == errors
        if best_score >= -1:
            best_flip = 0
        count = ((errors ^ best_flip) & information).bit_count()
        outcomes[name] = (count, found, bool(best_flip), time.process_time_ns() - start)
    return outcomes, pre_cpu, score(errors), original, within_pool(errors) and bool(original), reach



def evaluate(path, decoder, multi_center=False, use_soft=False, measure=search):
    with path.open() as stream:
        n, k, frames, snr = stream.readline().split()
        n, k, frames, snr = int(n), int(k), int(frames), float(snr)
        matrix = [list(map(int, stream.readline().split())) for _ in range(n - k)]
        moves = [1 << i for i in range(k)]
        for row, check in enumerate(matrix):
            assert len(check) == n and word(check[k:]) == (1 << row)
            for i, x in enumerate(check[:k]):
                if x:
                    moves[i] |= 1 << (k + row)

        def encode(info):
            result = 0
            for index in bit_indices(info):
                result ^= moves[index]
            return result

        before = resource.getrusage(resource.RUSAGE_CHILDREN)
        with path.open("rb") as binary:
            result = subprocess.run([decoder, "0", str(frames), "trace"],
                                    stdin=binary, capture_output=True, check=True)
        after = resource.getrusage(resource.RUSAGE_CHILDREN)
        trace_cpu = after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime
        votes = map(int, result.stdout.split())
        stride = k + 4
        projection = SoftProjection(moves, n) if use_soft else None
        soft_frame = struct.Struct(f"<{n}f") if use_soft else None
        frame_stride = 7 * stride + (6 * soft_frame.size if soft_frame else 0)
        assert len(result.stderr) == frames * frame_stride
        scale = .1 * 10 ** (.1 * snr)
        scores = {}
        common = Counter(frames=frames)
        degrees = Counter()
        with path.with_suffix(".a").open() as labels:
            for frame in range(frames):
                llrs = list(map(float, stream.readline().split()))
                truth = word(map(int, labels.readline().split()))
                vote = word(itertools.islice(votes, n))
                assert len(llrs) == n and vote == encode(vote & ((1 << k) - 1))
                assert truth == encode(truth & ((1 << k) - 1))
                offset = frame_stride * frame
                words = [word(result.stderr[j+4:j+stride])
                         for j in range(offset, offset + 7 * stride, stride)]
                assert words[0] == vote & ((1 << k) - 1)
                soft_centers = None
                if projection is not None:
                    start = time.process_time_ns()
                    soft_centers = []
                    for i, raw in enumerate(words[1:]):
                        endpoint = soft_frame.unpack_from(result.stderr, offset + 7 * stride + i * soft_frame.size)
                        assert word(int(x < 0) for x in endpoint[:k]) == raw
                        projected, steps = projection.project(endpoint, encode)
                        assert projected == encode(projected & ((1 << k) - 1))
                        soft_centers.append(projected)
                        common["projection_steps"] += steps
                    common["soft_projection_cpu_ns"] += time.process_time_ns() - start
                outcomes, pre, truth_delta, original, in_pool, reach = measure(
                    vote, words[1:], llrs, truth, moves, scale, multi_center, soft_centers)
                common.update(errors=original, frame_errors=bool(original), prep_cpu_ns=pre,
                              truth_preferred=original > 0 and truth_delta < -.01,
                              truth_within_degree3=0 < original <= 3,
                              truth_in_pool_degree3=in_pool and 0 < original <= 3, **reach)
                if original:
                    degrees[str(min(original, 4))] += 1
                for name, (errors, found, changed, cpu) in outcomes.items():
                    stats = scores.setdefault(name, Counter())
                    stats.update(errors=errors, frame_errors=bool(errors),
                                 better=errors < original, worse=errors > original,
                                 found=found, changed=changed, scoring_cpu_ns=cpu)
                    if name not in ("rank", "projected"):
                        rank_errors, rank_found, _, _ = outcomes["rank"]
                        stats.update(only_correct=errors == 0 and rank_errors > 0,
                                     only_rank_correct=errors > 0 and rank_errors == 0,
                                     only_found=found and not rank_found,
                                     only_rank_found=rank_found and not found)
        assert next(votes, None) is None
    return dict(common=common, error_degrees_4_includes_larger=degrees,
                trace_cpu_seconds=trace_cpu, shortlist=scores)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("decoder", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("inputs", nargs="+", type=Path)
    parser.add_argument("--trajectories", action="store_true")
    parser.add_argument("--soft", action="store_true")
    args = parser.parse_args()
    with args.output.open("x") as stream:
        rows = {}
        for path in args.inputs:
            rows[str(path)] = evaluate(path, args.decoder.resolve(), args.trajectories or args.soft, args.soft)
            print(path, rows[str(path)], flush=True)
        json.dump(rows, stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    main()
