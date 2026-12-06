#pragma once

// Algorithm 2 of Wan and Zhang, arXiv:2602.01174. Column elimination
// stops at the first reliability prefix that can realize the syndrome.
// A rank-ordered generator then searches only beyond that prefix.
Answer elimination_orb(const Code& code, const Frame& frame, bool even_code,
                       Word fixed_zero, int64_t deadline) {
    if (!frame.target) return {0, 0, 0, true};
    std::array<int, max_bits> order{};
    int n = 0;
    for (int coordinate : frame.order) {
        if (!(fixed_zero & bit(coordinate))) order[n++] = coordinate;
    }
    const int midpoint = (n - 1) / 2;
    const Cost smallest = frame.weight[order[0]];
    const Cost delta = frame.weight[order[midpoint]] - smallest;
    const Cost intercept = delta > 0
        ? std::max(Cost{0}, (smallest * midpoint + delta / 2) / delta - 1) : 0;
    std::array<Syndrome, max_bits> columns{};
    std::array<Cost, max_bits> rank_cost{};
    for (int i = 0; i < n; ++i) {
        columns[i] = code.column[order[i]];
        rank_cost[order[i]] = intercept + i + 1;
    }
    const auto weight = [&](Word correction) {
        Cost result = 0;
        for (Word x = correction; x; x &= x - 1) result += rank_cost[first(x)];
        return result;
    };
    std::array<Syndrome, 64> image{};
    std::array<Word, 64> preimage{};
    std::array<Word, max_bits> moves{};
    int nullity = 0;
    const auto reduce = [&](Syndrome& syndrome, Word& correction) {
        while (syndrome) {
            const int pivot = 63 - __builtin_clzll(syndrome);
            if (!image[pivot]) return pivot;
            syndrome ^= image[pivot];
            correction ^= preimage[pivot];
        }
        return -1;
    };
    int prefix = 0;
    Word incumbent = 0;
    for (; prefix < n;) {
        Syndrome column = columns[prefix];
        Word pre = bit(order[prefix]);
        ++prefix;
        const int pivot = reduce(column, pre);
        if (pivot < 0) {
            moves[nullity++] = pre;
            continue;
        }
        image[pivot] = column;
        preimage[pivot] = pre;
        Syndrome target = frame.target;
        incumbent = 0;
        if (reduce(target, incumbent) < 0) break;
        if (cpu_ns() >= deadline) {
            const Word fallback = Basis(code, frame).solve(frame.target);
            return {fallback, frame.cost(fallback)};
        }
    }

    Cost best_weight = weight(incumbent);
    uint64_t work = 0;
    bool expired = false;
    const auto prefix_search = [&](auto&& recurse, int i, Word correction) -> void {
        if (expired) return;
        if (i != nullity) {
            recurse(recurse, i + 1, correction);
            recurse(recurse, i + 1, correction ^ moves[i]);
            return;
        }
        if ((work++ % 32 == 0) && cpu_ns() >= deadline) {
            expired = true;
            return;
        }
        const auto candidate = weight(correction);
        if (candidate < best_weight) {
            best_weight = candidate;
            incumbent = correction;
        }
    };
    // The particular solution already covers the zero-nullity case.
    if (nullity) prefix_search(prefix_search, 0, incumbent);
    const int required_parity = even_code ? parity(frame.hard) : 0;
    const int minimum_rank = prefix + 1;
    const auto visit = [&](auto&& recurse, int from, int remaining, int sum,
                           Syndrome syndrome, Word correction) -> bool {
        if (remaining == 1) {
            if ((++work % 64 == 0) && cpu_ns() >= deadline) {
                expired = true;
                return true;
            }
            if ((syndrome ^ columns[sum - 1]) != frame.target) return false;
            incumbent = correction | bit(order[sum - 1]);
            return true;
        }
        const int suffix_max = (remaining - 1) * (2 * n - remaining + 2) / 2;
        const int end_distinct = (sum - remaining * (remaining - 1) / 2) / remaining;
        const int end_prefix = (sum - minimum_rank - (remaining - 1) * (remaining - 2) / 2) / (remaining - 1);
        for (int i = std::max(from, sum - suffix_max); i <= std::min(end_distinct, end_prefix); ++i) {
            if (recurse(recurse, i + 1, remaining - 1, sum - i,
                        syndrome ^ columns[i - 1], correction | bit(order[i - 1]))) return true;
        }
        return false;
    };
    if (prefix == n || expired) return {incumbent, frame.cost(incumbent), work};
    for (Cost sum = intercept + minimum_rank; sum < best_weight; ++sum) {
        if (cpu_ns() >= deadline) return {incumbent, frame.cost(incumbent), work};
        for (int w = even_code && !required_parity ? 2 : 1; w <= n; w += even_code ? 2 : 1) {
            const Cost ranks = sum - intercept * w;
            if (ranks < w * (w - 1) / 2 + std::max(w, minimum_rank)) break;
            if (ranks > w * (2 * n - w + 1) / 2) continue;
            if (visit(visit, 1, w, ranks, 0, 0)) {
                return {incumbent, frame.cost(incumbent), work};
            }
        }
    }
    return {incumbent, frame.cost(incumbent), work};
}
