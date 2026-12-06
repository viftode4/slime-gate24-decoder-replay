#pragma once

// Locally constrained OSD (Liang and Ma, Alg. 2 and Eq. 51).
// The trellis paths are enumerated by sidetracks from optimal suffixes.
template<unsigned Width>
Answer lc_osd(const Frame& frame, const Basis& basis, int n, double scale, int64_t deadline) {
    constexpr unsigned states = 1u << Width;
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    const int k = basis.moves.size();
    Word useful = 0;
    for (int i : basis.free_bits) useful |= bit(i);
    std::array<int, Width> positions;
    unsigned width = 0;
    double dai = 0;
    for (auto i = frame.order.rbegin(); i != frame.order.rend(); ++i) {
        if (useful & bit(*i)) continue;
        if (width < Width) {
            positions[width++] = *i;
        } else {
            const double w = frame.weight[*i];
            dai += w / (1 + std::exp(scale * w));
        }
    }
    auto project = [&](Word correction) {
        unsigned mask = 0;
        for (unsigned j = 0; j < width; ++j) mask |= unsigned(!!(correction & bit(positions[j]))) << j;
        return mask;
    };
    const unsigned start_state = project(center);
    std::array<unsigned, max_bits> projection;
    std::array<Cost, max_bits> paid;
    for (int i = 0; i < k; ++i) {
        projection[i] = project(basis.moves[i]);
        paid[i] = frame.weight[basis.free_bits[i]];
    }

    struct Cell {
        Cost cost;
        Word move;
        bool flip;
    };
    const unsigned count_states = 1u << width;
    std::array<std::array<Cell, states>, max_bits + 1> table;
    table[k][0] = {0, 0, false};
    for (unsigned state = 1; state < count_states; ++state) {
        const unsigned lowest = state & -state;
        table[k][state] = {table[k][state ^ lowest].cost +
                           frame.weight[positions[__builtin_ctz(lowest)]], 0, false};
    }
    for (int i = k - 1; i >= 0; --i) {
        if (i % 8 == 0 && cpu_ns() >= deadline) return best;
        const unsigned effect = projection[i];
        for (unsigned state = 0; state < count_states; ++state) {
            const Cell& stay = table[i + 1][state];
            const Cell& flip = table[i + 1][state ^ effect];
            const Cost alternate = paid[i] + flip.cost;
            table[i][state] = alternate < stay.cost
                ? Cell{alternate, flip.move ^ basis.moves[i], true}
                : Cell{stay.cost, stay.move, false};
        }
    }

    const Cell& initial = table[0][start_state];
    const Word first_correction = center ^ initial.move;
    best.consider(first_correction, frame.cost(first_correction));
    ++best.work;
    if (best.value <= initial.cost) {
        best.certified = true;
        return best;
    }
    if (best.value < initial.cost + dai) return best;

    struct Sidetrack {
        Cost extra;
        Word change;
        int layer;
        unsigned onward_state;
    };
    struct HeapNode {
        unsigned deviation, left, right, rank;
    };
    std::vector<Sidetrack> sidetracks;
    std::vector<HeapNode> nodes{{0, 0, 0, 0}};
    sidetracks.reserve(k * count_states);
    nodes.reserve(1 + 3 * k * count_states);

    // Inserting a sidetrack into a persistent leftist heap keeps the
    // successor's heap available to all preceding trellis states.
    auto insert = [&](auto&& recurse, unsigned old, unsigned edge) -> unsigned {
        if (!old || sidetracks[edge].extra < sidetracks[nodes[old].deviation].extra) {
            nodes.push_back({edge, old, 0, 1});
            return nodes.size() - 1;
        }
        HeapNode updated = nodes[old];
        updated.right = recurse(recurse, updated.right, edge);
        if (nodes[updated.left].rank < nodes[updated.right].rank) std::swap(updated.left, updated.right);
        updated.rank = nodes[updated.right].rank + 1;
        nodes.push_back(updated);
        return nodes.size() - 1;
    };

    constexpr unsigned unbuilt = ~0u;
    std::array<std::array<unsigned, states>, max_bits> visited;
    for (int i = 0; i < k; ++i) std::fill_n(visited[i].begin(), count_states, unbuilt);
    auto heap_for = [&](auto&& recurse, int i, unsigned state) -> unsigned {
        if (i == k) return 0;
        unsigned& root = visited[i][state];
        if (root != unbuilt) return root;
        const bool flip = table[i][state].flip;
        const unsigned take = state ^ (flip ? projection[i] : 0);
        const unsigned leave = state ^ (flip ? 0 : projection[i]);
        const Cell& alternate = table[i + 1][leave];
        const Cost extra = alternate.cost + (flip ? 0 : paid[i]) - table[i][state].cost;
        const Word change = alternate.move ^ (flip ? 0 : basis.moves[i]) ^ table[i][state].move;
        sidetracks.push_back({extra, change, i + 1, leave});
        const unsigned edge = sidetracks.size() - 1;
        root = insert(insert, recurse(recurse, i + 1, take), edge);
        return root;
    };

    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    struct Candidate {
        Cost priority, base_cost;
        Word base;
        unsigned head;
        bool operator>(const Candidate& other) const { return priority > other.priority; }
    };
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<Candidate>> queue;
    auto push = [&](unsigned head, Cost paid, Word guess) {
        if (!head) return;
        const Cost priority = paid + sidetracks[nodes[head].deviation].extra;
        if (priority < best.value) queue.push({priority, paid, guess, head});
    };

    push(heap_for(heap_for, 0, start_state), initial.cost, first_correction);
    while (!queue.empty() && queue.top().priority < best.value) {
        if (best.work % 16 == 1 && cpu_ns() >= deadline) return best;
        const Candidate candidate = queue.top();
        queue.pop();
        const auto& node = nodes[candidate.head];
        const auto& edge = sidetracks[node.deviation];
        const Word correction = candidate.base ^ edge.change;
        ++best.work;
        if (lower(correction) < best.value) best.consider(correction, cost.dense(correction));
        if (best.value < candidate.priority + dai) return best;
        push(node.left, candidate.base_cost, candidate.base);
        push(node.right, candidate.base_cost, candidate.base);
        const int next_layer = edge.layer;
        const unsigned next_state = edge.onward_state;
        push(heap_for(heap_for, next_layer, next_state), candidate.priority, correction);
    }
    best.certified = true;
    return best;
}
