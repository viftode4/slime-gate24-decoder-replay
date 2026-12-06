#pragma once

// The supported half-rate matrices have at most 64 free coordinates.
// A 64-bit bucket avoids a wide shift and a wide mask for each rank pair.
void compact_zero(const Frame& frame, const Basis& basis, Word center,
                  const CostTable& cost, const QuantizedBound& lower,
                  int64_t deadline, Answer& best, unsigned first_limit) {
    constexpr unsigned width = 10;
    const auto& free = basis.free_bits;
    if (free.size() > 64) {
        zero_residual(frame, basis, center, cost, lower, deadline, best);
        return;
    }
    Word free_mask = 0;
    for (int coordinate : free) free_mask |= bit(coordinate);
    std::array<Word, width> pivots{};
    unsigned size = 0;
    for (auto position = frame.order.rbegin(); position != frame.order.rend(); ++position) {
        const Word coordinate = bit(*position);
        if (coordinate & free_mask) continue;
        pivots[size++] = coordinate;
        if (size == width) break;
    }
    const auto project = [&](Word correction) {
        unsigned mask = 0;
        for (unsigned index = 0; index < size; ++index) {
            mask |= bool(correction & pivots[index]) << index;
        }
        return mask;
    };
    const unsigned target = project(center);
    std::array<uint64_t, 1u << width> matching{};
    std::array<unsigned, 64> signatures;
    std::array<Cost, 64> paid;
    for (unsigned rank = 0; rank < free.size(); ++rank) {
        signatures[rank] = project(basis.moves[rank]);
        matching[signatures[rank]] |= uint64_t{1} << rank;
        paid[rank] = frame.weight[free[rank]];
    }

    for (unsigned lightest = 0; lightest < first_limit && lightest + 2 < free.size(); ++lightest) {
        if (paid[lightest] + paid[lightest + 1] + paid[lightest + 2] >= best.value) break;
        if ((lightest % 4 == 0) && cpu_ns() >= deadline) break;
        const Word single = center ^ basis.moves[lightest];
        const unsigned needed = target ^ signatures[lightest];
        for (unsigned second = lightest + 1; second + 1 < free.size(); ++second) {
            const Cost partial = paid[lightest] + paid[second];
            if (partial + paid[second + 1] >= best.value) break;
            uint64_t thirds = matching[needed ^ signatures[second]] & (UINT64_MAX << (second + 1));
            while (thirds) {
                const int third = __builtin_ctzll(thirds);
                thirds &= thirds - 1;
                if (partial + paid[third] >= best.value) break;
                const Word correction = single ^ basis.moves[second] ^ basis.moves[third];
                if (lower(correction) >= best.value) continue;
                ++best.work;
                best.consider(correction, cost.dense(correction));
            }
        }
    }
}

template<unsigned first_limit>
void narrow_rescue(const Frame& frame, const Basis& basis, Word center,
                   const CostTable& cost, const QuantizedBound& lower,
                   int64_t deadline, Answer& best, double scale) {
    if (best.value * scale > 32) {
        projected_triples(frame, basis, center, cost, lower, deadline, best);
    } else {
        compact_zero(frame, basis, center, cost, lower, deadline, best, first_limit);
    }
}
