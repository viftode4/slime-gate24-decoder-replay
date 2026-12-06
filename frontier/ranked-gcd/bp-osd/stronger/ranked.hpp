#pragma once

// Rank-ordered search over the reliability-adaptive free set, scored under
// the measured LLRs. The optional stop combines a rank-fit free-word cost
// with the AWGN expected parity penalty. It is a heuristic, not a certificate.
Answer ranked_gcd(const Frame& frame, const Basis& basis, int n, int64_t deadline,
                  double llr_scale, bool use_stop) {
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    const int k = static_cast<int>(basis.free_bits.size());
    if (!best.value || !k) {
        best.certified = true;
        return best;
    }

    Cost intercept = 0;
    double slope = 0;
    const auto weight = [&](int rank) { return frame.weight[basis.free_bits[rank]]; };
    if (k >= 3) {
        const int median = k / 2;
        const Cost delta = weight(median) - weight(0);
        if (delta > 0) {
            intercept = std::clamp<Cost>((weight(0) * median + delta / 2) / delta - 1, 0, k);
            slope = static_cast<double>(delta) / median;
        }
    }

    double expected_pivot_cost = 0;
    if (use_stop && slope > 0) {
        Word free = 0;
        for (int position : basis.free_bits) free |= bit(position);
        for (int i = 0; i < n; ++i) {
            if (!(bit(i) & free)) {
                const double w = frame.weight[i];
                const double mass_ratio = std::exp(-llr_scale * w);
                expected_pivot_cost += w * mass_ratio / (1. + mass_ratio);
            }
        }
    }
    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    auto visit = [&](auto&& recurse, int first_rank, int count,
                     int sum, Word guess, Cost paid) -> bool {
        if (count == 1) {
            if ((best.work % 32 == 0) && cpu_ns() >= deadline) return true;
            ++best.work;
            if (paid + weight(sum - 1) >= best.value) return false;
            const Word corrected = guess ^ basis.moves[sum - 1];
            if (lower(corrected) < best.value) best.consider(corrected, cost.dense(corrected));
            return best.value == 0;
        }
        const int max_rest = (count - 1) * (2 * k - count + 2) / 2;
        const int last = (sum - count * (count - 1) / 2) / count;
        for (int rank = std::max(first_rank, sum - max_rest); rank <= last; ++rank) {
            const Cost next = paid + weight(rank - 1);
            if (next >= best.value) break;
            if (recurse(recurse, rank + 1, count - 1, sum - rank,
                        guess ^ basis.moves[rank - 1], next)) return true;
        }
        return false;
    };

    for (Cost sum = intercept + 1; sum <= intercept * k + k * (k + 1) / 2; ++sum) {
        if (cpu_ns() >= deadline) return best;
        if (use_stop && slope > 0 && best.value < slope * sum + expected_pivot_cost) return best;
        for (int order = 1; order <= k; ++order) {
            const Cost rank_sum = sum - intercept * order;
            if (rank_sum < order * (order + 1) / 2) break;
            if (rank_sum > order * (2 * k - order + 1) / 2) continue;
            if (visit(visit, 1, order, rank_sum, center, 0)) {
                best.certified = best.value == 0;
                return best;
            }
        }
    }
    best.certified = true;
    return best;
}
