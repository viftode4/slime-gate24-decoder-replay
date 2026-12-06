#pragma once

// Store the inverse column map inline. Small synthetic controls can have
// collisions in syndrome space, so a key holds every matching coordinate.
class SyndromeColumns {
    std::array<Syndrome, 512> keys{};
    std::array<Word, 512> locations{};
    static size_t index(Syndrome syndrome) {
        syndrome ^= syndrome >> 33;
        syndrome *= 0xff51afd7ed558ccdULL;
        syndrome ^= syndrome >> 33;
        return syndrome & 511;
    }

public:
    explicit SyndromeColumns(const Code& code) {
        for (int bit = 0; bit < code.n; ++bit) {
            const Syndrome value = code.column[bit];
            if (!value) continue;
            size_t slot = index(value);
            while (keys[slot] && keys[slot] != value) slot = (slot + 1) & 511;
            keys[slot] = value;
            locations[slot] |= Word{1} << bit;
        }
    }

    Word find(Syndrome value) const {
        size_t slot = index(value);
        while (keys[slot] && keys[slot] != value) slot = (slot + 1) & 511;
        return locations[slot];
    }
};

// One-line logistic rank order shared between ORBGRAND and the one-column
// completion arm. The latter uses Algorithm 1 and Eq. (8) of arXiv:2503.22885.
template<bool soft_completion>
Answer guess_noise(const Code& code, const Frame& frame, bool even_code, double scale,
                   const SyndromeColumns& lookup, int64_t deadline) {
    const int n = code.n;
    std::array<Syndrome, max_bits> columns{};
    std::array<double, max_bits> damping{};
    double hard_mass = 1.;
    for (int i = 0; i < n; ++i) {
        columns[i] = code.column[frame.order[i]];
        if constexpr (soft_completion) {
            damping[frame.order[i]] = std::exp(-scale * frame.weight[frame.order[i]]);
            hard_mass /= 1. + damping[frame.order[i]];
        }
    }
    const int midpoint_rank = (n - 1) / 2;
    const Cost smallest = frame.weight[frame.order[0]];
    const Cost delta = frame.weight[frame.order[midpoint_rank]] - smallest;
    const Cost intercept = delta > 0
        ? std::max(Cost{0}, (smallest * midpoint_rank + delta / 2) / delta - 1) : 0;
    const Cost max_sum = intercept * n + n * (n + 1) / 2;
    constexpr int list_max = 5;
    constexpr double theta = .7;
    const double code_density = std::ldexp(1., -static_cast<int>(code.checks.size()));
    const int required_parity = even_code ? parity(frame.hard) : 0;
    std::array<Word, list_max> candidates{};
    int candidate_count = 0;
    uint64_t work = 0;
    double noise_mass = 0., list_mass = 0.;
    Answer best{0, std::numeric_limits<Cost>::max()};
    auto query = [&](Syndrome residual, Word correction, double mass) {
        ++work;
        if constexpr (soft_completion) noise_mass += mass;
        if (!residual) {
            best = {correction, frame.cost(correction)};
            return true;
        }
        if constexpr (!soft_completion) return false;

        for (Word positions = lookup.find(residual); positions; positions &= positions - 1) {
            const Word completed = correction ^ bit(first(positions));
            if (std::find(candidates.begin(), candidates.begin() + candidate_count, completed) !=
                candidates.begin() + candidate_count) continue;
            candidates[candidate_count++] = completed;
            const Cost cost = frame.cost(completed);
            best.consider(completed, cost);
            list_mass += hard_mass * std::exp(-scale * cost);
            const double outside = std::max(0., 1. - noise_mass - list_mass) * code_density;
            if (candidate_count == list_max || outside * (1. - theta) <= list_mass * theta) return true;
        }
        return false;
    };
    bool stopped = query(frame.target, 0, hard_mass);
    auto visit = [&](auto&& recurse, int first_rank, int remaining, int rank_sum,
                     Syndrome residual, Word correction, double mass) -> bool {
        if (remaining == 1) {
            if ((work % 32 == 0) && cpu_ns() >= deadline) return true;
            const int pos = frame.order[rank_sum - 1];
            if constexpr (soft_completion) mass *= damping[pos];
            return query(residual ^ columns[rank_sum - 1], correction | bit(pos), mass);
        }
        const int suffix_max = (remaining - 1) * (2 * n - remaining + 2) / 2;
        const int end = (rank_sum - remaining * (remaining - 1) / 2) / remaining;
        for (int i = std::max(first_rank, rank_sum - suffix_max); i <= end; ++i) {
            const int pos = frame.order[i - 1];
            double next_mass = mass;
            if constexpr (soft_completion) next_mass *= damping[pos];
            if (recurse(recurse, i + 1, remaining - 1, rank_sum - i,
                        residual ^ columns[i - 1], correction | bit(pos), next_mass)) return true;
        }
        return false;
    };
    // A one-column completion on an even code can start from an odd word.
    const bool parity_filter = even_code && !soft_completion;
    for (Cost sum = intercept + 1; sum <= max_sum && !stopped; ++sum) {
        if (cpu_ns() >= deadline) break;
        for (int w = parity_filter && !required_parity ? 2 : 1; w <= n; w += parity_filter ? 2 : 1) {
            const Cost rank_sum = sum - intercept * w;
            if (rank_sum < w * (w + 1) / 2) break;
            if (rank_sum > w * (2 * n - w + 1) / 2) continue;
            if (visit(visit, 1, w, rank_sum, frame.target, 0, hard_mass)) {
                stopped = true;
                break;
            }
        }
    }
    if (best.value == std::numeric_limits<Cost>::max()) {
        const Word center = Basis(code, frame).solve(frame.target);
        best = {center, frame.cost(center)};
    }
    best.work = work;
    return best;
}
