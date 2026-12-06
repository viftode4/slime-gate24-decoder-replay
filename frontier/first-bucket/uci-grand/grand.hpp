#pragma once

Answer scored_gcd(const Frame& frame, const Basis& basis, int n, int64_t deadline, double llr_scale, bool use_dai) {
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    if (!best.value || basis.moves.empty()) return best;
    double expected_pivot_cost = 0;
    if (use_dai) {
        Word free_mask = 0;
        for (int coordinate : basis.free_bits) free_mask |= bit(coordinate);
        for (int coordinate = 0; coordinate < n; ++coordinate) {
            if (free_mask & bit(coordinate)) continue;
            const double weight = frame.weight[coordinate];
            expected_pivot_cost += weight / (1 + std::exp(llr_scale * weight));
        }
    }
    const size_t size = basis.free_bits.size();
    const auto weight = [&](unsigned rank) { return frame.weight[basis.free_bits[rank]]; };
    const auto move = [&](unsigned rank) { return basis.moves[rank]; };
    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    std::priority_queue<Guess, std::vector<Guess>, std::greater<Guess>> queue;
    queue.push({weight(0), 0, center ^ move(0)});
    while (!queue.empty() && queue.top().partial < best.value) {
        if ((best.work % 32 == 0) && cpu_ns() >= deadline) return best;
        const Guess current = queue.top();
        if (use_dai && best.value <= current.partial + expected_pivot_cost) return best;
        queue.pop();
        ++best.work;
        if (lower(current.correction) < best.value) {
            best.consider(current.correction, cost.dense(current.correction));
        }
        const size_t next = current.last + 1;
        if (next == size) continue;
        const Cost extra = weight(next);
        const Word extended = current.correction ^ move(next);
        const Cost shifted = current.partial + extra - weight(current.last);
        if (shifted < best.value) {
            queue.push({shifted, next, extended ^ move(current.last)});
        }
        if (current.partial + extra < best.value) {
            queue.push({current.partial + extra, next, extended});
        }
    }
    best.certified = true;
    return best;
}

// Enumerate distinct ranksby composite logistic weight, then Hamming
// weight, following the reference one-line ORBGRAND intercept and schedule.
Answer orbgrand(const Code& code, const Frame& frame, bool even_code, Word fixed_zero, int64_t deadline) {
    std::array<int, max_bits> order{};
    int n = 0;
    for (int i : frame.order) {
        if (!(fixed_zero & bit(i))) order[n++] = i;
    }
    std::array<Syndrome, max_bits> columns{};
    for (int i = 0; i < n; ++i) columns[i] = code.column[order[i]];
    const int midpoint_rank = (n - 1) / 2;
    const Cost smallest = frame.weight[order[0]];
    const Cost delta = frame.weight[order[midpoint_rank]] - smallest;
    const Cost intercept = delta > 0
        ? std::max(Cost{0}, (smallest * midpoint_rank + delta / 2) / delta - 1) : 0;
    const Cost max_sum = intercept * n + n * (n + 1) / 2;
    const int required_parity = even_code ? parity(frame.hard) : 0;
    uint64_t work = 1;
    Word hit = 0;
    bool timed_out = false;
    auto visit = [&](auto&& recurse, int first_rank, int remaining, int rank_sum,
                     Syndrome syndrome, Word correction) -> bool {
        if (remaining == 1) {
            if ((++work % 64 == 0) && cpu_ns() >= deadline) {
                timed_out = true;
                return true;
            }
            if ((syndrome ^ columns[rank_sum - 1]) != frame.target) return false;
            hit = correction | bit(order[rank_sum - 1]);
            return true;
        }
        const int suffix_max = (remaining - 1) * (2 * n - remaining + 2) / 2;
        const int end = (rank_sum - remaining * (remaining - 1) / 2) / remaining;
        for (int i = std::max(first_rank, rank_sum - suffix_max); i <= end; ++i) {
            if (recurse(recurse, i + 1, remaining - 1, rank_sum - i,
                        syndrome ^ columns[i - 1], correction | bit(order[i - 1]))) {
                return true;
            }
        }
        return false;
    };
    for (Cost sum = intercept + 1; sum <= max_sum && !timed_out; ++sum) {
        if (cpu_ns() >= deadline) break;
        for (int w = even_code && !required_parity ? 2 : 1; w <= n; w += even_code ? 2 : 1) {
            const Cost rank_sum = sum - intercept * w;
            if (rank_sum < w * (w + 1) / 2) break;
            if (rank_sum > w * (2 * n - w + 1) / 2) continue;
            if (visit(visit, 1, w, rank_sum, 0, 0)) {
                if (!timed_out) return {hit, frame.cost(hit), work};
                break;
            }
        }
    }
    // A code-valid order-zero fallback also makes abandoned guesses visible
    // without dropping difficult frames from paired statistics.
    const Basis basis(code, frame);
    const Word center = basis.solve(frame.target);
    return {center, frame.cost(center), work};
}
