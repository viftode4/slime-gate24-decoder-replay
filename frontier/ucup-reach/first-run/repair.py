"""Compare two bounded, parity-preserving refinements of the archived UCup vote."""
import argparse
from collections import Counter
import itertools
import json
import math
from pathlib import Path
import resource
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


def search(vote, trajectories, llrs, truth, moves, scale):
    errors = vote ^ truth
    delta = []
    reliability = []
    observed = [decode_snr(llrs[i:i + 2], scale) for i in range(0, len(llrs), 2)]
    for symbol, y in enumerate(observed):
        base = (vote >> (2 * symbol)) & 3
        raw = [objective(y, base ^ action, scale) for action in range(4)]
        delta.append(tuple(value - raw[0] for value in raw))
        ranked = sorted(raw)
        reliability.append(ranked[1] - ranked[0])
    def score(flip):
        return sum(delta[i][action] for i, action in symbol_flips(flip))

    start = time.process_time_ns()
    single_cost = [score(move) for move in moves]
    by_delta = sorted(range(len(moves)), key=lambda i: single_cost[i])
    by_disagreement = sorted(range(len(moves)), key=lambda i: (
        -sum((alternative ^ vote) >> i & 1 for alternative in trajectories), single_cost[i]))
    pool = list(dict.fromkeys(by_delta[:8] + by_disagreement[:8] + by_delta))[:POOL]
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
    pre_cpu = time.process_time_ns() - start
    k = len(moves)
    information = (1 << k) - 1
    outcomes = {}
    for name, shortlist in (("rank", order), ("projected", compact_order)):
        start = time.process_time_ns()
        best_score, best_flip = 0., 0
        found = False
        for pattern in shortlist:
            flip = 0
            for index in pattern:
                flip ^= moves[pool[index]]
            value = score(flip)
            if value < best_score:
                best_score, best_flip = value, flip
            found |= flip == errors
        if best_score >= -1:
            best_flip = 0
        count = ((errors ^ best_flip) & information).bit_count()
        outcomes[name] = (count, found, bool(best_flip), time.process_time_ns() - start)
    return outcomes, pre_cpu, score(errors), (errors & information).bit_count(), (
        (errors & information) != 0 and
        all(i in pool for i in bit_indices(errors & information)))


def evaluate(path, decoder):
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
        assert len(result.stderr) == frames * 7 * stride
        scale = .1 * 10 ** (.1 * snr)
        scores = {name: Counter() for name in ("rank", "projected")}
        common = Counter(frames=frames)
        degrees = Counter()
        with path.with_suffix(".a").open() as labels:
            for frame in range(frames):
                llrs = list(map(float, stream.readline().split()))
                truth = word(map(int, labels.readline().split()))
                vote = word(itertools.islice(votes, n))
                assert len(llrs) == n and vote == encode(vote & ((1 << k) - 1))
                assert truth == encode(truth & ((1 << k) - 1))
                offset = 7 * stride * frame
                words = [word(result.stderr[j+4:j+stride])
                         for j in range(offset, offset + 7 * stride, stride)]
                assert words[0] == vote & ((1 << k) - 1)
                outcomes, pre, truth_delta, original, in_pool = search(
                    vote, words[1:], llrs, truth, moves, scale)
                common.update(errors=original, frame_errors=bool(original), prep_cpu_ns=pre,
                              truth_preferred=original > 0 and truth_delta < -.01,
                              truth_within_degree3=0 < original <= 3,
                              truth_in_pool_degree3=in_pool and 0 < original <= 3)
                if original:
                    degrees[str(min(original, 4))] += 1
                for name, (errors, found, changed, cpu) in outcomes.items():
                    scores[name].update(errors=errors, frame_errors=bool(errors),
                                        better=errors < original, worse=errors > original,
                                        found=found, changed=changed, scoring_cpu_ns=cpu)
        assert next(votes, None) is None
    return dict(common=common, error_degrees_4_includes_larger=degrees,
                trace_cpu_seconds=trace_cpu, shortlist=scores)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("decoder", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("inputs", nargs="+", type=Path)
    args = parser.parse_args()
    with args.output.open("x") as stream:
        rows = {}
        for path in args.inputs:
            rows[str(path)] = evaluate(path, args.decoder.resolve())
            print(path, rows[str(path)], flush=True)
        json.dump(rows, stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    main()
