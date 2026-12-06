#pragma once

// Index single moves by their signature. For a pair of earlier ranks,
// a zero-residual triple needs only the matching bucket of third ranks.
void zero_residual(const Frame& frame, const Basis& basis, Word center,
                   const CostTable& cost, const QuantizedBound& lower,
                   int64_t deadline, Answer& best) {
    constexpr unsigned width = 10;
    const auto& free = basis.free_bits;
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
        for (unsigned i = 0; i < size; ++i) mask |= bool(correction & pivots[i]) << i;
        return mask;
    };
    const unsigned target = project(center);
    std::array<Word, 1u << width> matching{};
    std::array<unsigned, max_bits> signatures;
    std::array<Cost, max_bits> paid;
    for (unsigned rank = 0; rank < free.size(); ++rank) {
        signatures[rank] = project(basis.moves[rank]);
        matching[signatures[rank]] |= bit(rank);
        paid[rank] = frame.weight[free[rank]];
    }

    for (unsigned first_rank = 0; first_rank + 2 < free.size(); ++first_rank) {
        if (paid[first_rank] + paid[first_rank + 1] + paid[first_rank + 2] >= best.value) break;
        if ((first_rank % 4 == 0) && cpu_ns() >= deadline) break;
        const Word single = center ^ basis.moves[first_rank];
        const unsigned needed = target ^ signatures[first_rank];
        for (unsigned second = first_rank + 1; second + 1 < free.size(); ++second) {
            const Cost partial = paid[first_rank] + paid[second];
            if (partial + paid[second + 1] >= best.value) break;
            Word thirds = matching[needed ^ signatures[second]] & ~(bit(second + 1) - 1);
            while (thirds) {
                const int third = first(thirds);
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
