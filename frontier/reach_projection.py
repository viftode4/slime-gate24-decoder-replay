"""Compare triple ordering at fixed list sizes on the original reach misses."""
import argparse
from collections import Counter, defaultdict
import hashlib
from itertools import combinations
import json
from pathlib import Path
import random
import sys


from replay import bits, solve, xor_images


def ranks(columns, pivots, order, free, kernel, truth, true_ranks, llr, hard):
    width = min(12, len(order) - len(free))
    free_set = set(free)
    pivots_by_weight = [i for i in reversed(order) if i not in free_set][:width]
    weights = [0] * (1 << width)
    for mask in range(1, len(weights)):
        low = mask & -mask
        weights[mask] = weights[mask ^ low] + abs(llr[pivots_by_weight[low.bit_length() - 1]])
    def projection(word):
        return sum(((word >> i) & 1) << index for index, i in enumerate(pivots_by_weight))

    syndrome = 0
    for bit_index in bits(hard):
        syndrome ^= columns[bit_index]
    correction = solve(pivots, syndrome)
    center = projection(correction)
    projected = [projection(move) for move in kernel]
    paid = [abs(llr[i]) for i in free]
    assert correction ^ kernel[true_ranks[0]] ^ kernel[true_ranks[1]] ^ kernel[true_ranks[2]] == truth

    true_sum = sum(true_ranks)
    true_paid = sum(paid[i] for i in true_ranks)
    true_projection = weights[projection(truth)]
    rank_reference, rank_paid, rank_projection = 1, 1, 1
    for i, j, k in combinations(range(len(free)), 3):
        triple = (i, j, k)
        rank_sum = i + j + k
        free_cost = paid[i] + paid[j] + paid[k]
        partial = center ^ projected[i] ^ projected[j] ^ projected[k]
        rank_reference += (rank_sum, triple) < (true_sum, true_ranks)
        rank_paid += (free_cost, rank_sum, triple) < (true_paid, true_sum, true_ranks)
        rank_projection += ((free_cost + weights[partial], rank_sum, triple)
                            < (true_paid + true_projection, true_sum, true_ranks))
    return dict(rank_sum=rank_reference, free_cost=rank_paid, projected_cost=rank_projection)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stronger_source", type=Path)
    parser.add_argument("observations", type=Path)
    args = parser.parse_args()
    sys.path.insert(0, str(args.stronger_source))
    from evaluate import SCALE, basis
    from family_dev import development_families

    cells = {}
    for line in args.observations.read_text().splitlines():
        cell = json.loads(line)
        s = cell['summary']
        cells[(s['family'], s['case'], s['snr_db'])] = cell
    totals = defaultdict(Counter)
    for family, code, seed in development_families():
        n, checks, generator, _ = code
        columns = [sum(1 << j for j, check in enumerate(checks) if check & (1 << i))
                   for i in range(n)]
        for index, snr in enumerate((1.0, 2.0)):
            cell = cells.pop((family, str(seed), snr))
            rng = random.Random((seed << 8) | index)
            sigma = (2 * len(generator) / n * 10 ** (snr / 10)) ** -0.5
            observations = []
            for baseline in cell['per_frame']['bounded_osd2']:
                sent = xor_images(rng.getrandbits(len(generator)), generator)
                llr = [round(SCALE * rng.gauss(-1 if sent & (1 << i) else 1, sigma))
                       for i in range(n)]
                observations.append(' '.join([f'{sent:x}', *map(str, llr)]))
                assert baseline['valid'] and baseline['osd2_complete']
                if not baseline['frame_error']:
                    continue
                hard = sum((x < 0) << i for i, x in enumerate(llr))
                truth = sent ^ hard
                if sum(abs(llr[i]) for i in bits(truth)) >= baseline['objective']:
                    continue
                order = sorted(range(n), key=lambda i: abs(llr[i]))
                pivots, kernel = basis(columns, order)
                pivot_mask = 0
                for _, preimage in pivots.values():
                    pivot_mask |= preimage
                free = [i for i in order if not (pivot_mask >> i) & 1]
                true_ranks = tuple(rank for rank, i in enumerate(free) if (truth >> i) & 1)
                if len(true_ranks) != 3:
                    continue
                totals[family]['eligible'] += 1
                positions = ranks(columns, pivots, order, free, kernel, truth, true_ranks, llr, hard)
                for method, rank in positions.items():
                    for cap in (256, 1024, 4096):
                        totals[family][f'{method}_at_{cap}'] += rank <= cap
            digest = hashlib.sha256('\n'.join(observations).encode()).hexdigest()
            assert digest == cell['summary']['observation_sha256']
    assert not cells
    print(json.dumps(totals, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
