#pragma once

// Index the two larger free ranks of each triple by their joint effect
// on the most reliable dependent coordinates.
Answer projected_osd3(const Frame& frame, const Basis& basis, int n, double scale,
                      int64_t start, int64_t deadline) {
    Answer best = bounded_osd(frame, basis, n, std::min(deadline, start + 255000),
                              false, scale, 32, true);
    const auto& free = basis.free_bits;
    const int k = free.size();
    if (!best.osd2_complete || best.certified || k < 3 || best.value * scale <= 32 ||
        frame.weight[free[0]] + frame.weight[free[1]] + frame.weight[free[2]] >= best.value) {
        return best;
    }

    constexpr int width = 10;
    constexpr int masks = 1 << width;
    struct Pair {
        uint16_t previous;
        uint8_t second;
        uint8_t third;
    };
    const int64_t triple_deadline = std::min({deadline, start + 255000, cpu_ns() + 50000});
    const Word center = basis.solve(frame.target);
    Word free_mask = 0;
    for (int i : free) free_mask |= bit(i);
    std::array<int, width> positions{};
    int size = 0;
    for (auto i = frame.order.rbegin(); i != frame.order.rend() && size < width; ++i) {
        if (!(free_mask & bit(*i))) positions[size++] = *i;
    }
    auto project = [&](Word correction) {
        unsigned mask = 0;
        for (int i = 0; i < size; ++i) mask |= !!(correction & bit(positions[i])) << i;
        return mask;
    };
    const unsigned projected_center = project(center);
    std::array<unsigned, max_bits> projection;
    std::array<Cost, max_bits> paid;
    for (int i = 0; i < k; ++i) {
        projection[i] = project(basis.moves[i]);
        paid[i] = frame.weight[free[i]];
    }

    std::array<uint16_t, masks> head{};
    std::array<Pair, max_bits * (max_bits - 1) / 2 + 1> pairs;
    int next_pair = 1;
    // Inserting in reverse puts smaller second ranks first within each
    // bucket, while requiring first < second < third avoids duplicates.
    for (int second = k - 2; second >= 1; --second) {
        if (cpu_ns() >= triple_deadline) return best;
        for (int third = k - 1; third > second; --third) {
            if (paid[0] + paid[second] + paid[third] >= best.value) continue;
            const auto signature = projection[second] ^ projection[third];
            pairs[next_pair] = {head[signature], static_cast<uint8_t>(second), static_cast<uint8_t>(third)};
            head[signature] = next_pair++;
        }
    }

    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    auto visit = [&](unsigned mask, Cost project_cost) {
        if (cpu_ns() >= triple_deadline) return false;
        for (int first = 0; first < k - 2; ++first) {
            if (project_cost + paid[first] + paid[first + 1] + paid[first + 2] >= best.value) break;
            const Word single = center ^ basis.moves[first];
            uint16_t position = head[projected_center ^ projection[first] ^ mask];
            while (position) {
                const auto [previous, second, third] = pairs[position];
                position = previous;
                if (second <= first || project_cost + paid[first] + paid[second] + paid[third] >= best.value) {
                    continue;
                }
                const Word correction = single ^ basis.moves[second] ^ basis.moves[third];
                if (lower(correction) >= best.value) continue;
                ++best.work;
                best.consider(correction, cost.dense(correction));
            }
        }
        return true;
    };
    // Visit residual masks by number of disagreements, with cheaper
    // dependent coordinates first within each Hamming weight.
    if (!visit(0, 0)) return best;
    Cost minimum_residual = 0;
    for (int weight = 1; weight <= size; ++weight) {
        minimum_residual += frame.weight[positions[size - weight]];
        if (minimum_residual + paid[0] + paid[1] + paid[2] >= best.value) break;
        const unsigned end = 1u << size;
        for (unsigned mask = (1u << weight) - 1; mask < end;) {
            Cost residual = 0;
            unsigned reversed = 0;
            for (unsigned set = mask; set; set &= set - 1) {
                const int index = size - 1 - __builtin_ctz(set);
                residual += frame.weight[positions[index]];
                reversed |= 1u << index;
            }
            if (!visit(reversed, residual)) return best;
            const unsigned trailing = mask & -mask;
            const unsigned next = mask + trailing;
            mask = next | (((next ^ mask) >> 2) / trailing);
        }
    }
    return best;
}
