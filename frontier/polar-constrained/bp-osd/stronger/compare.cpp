// Use the frozen candidate and its decoding primitives in this comparison.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wreturn-type"
#define main frozen_main
#include "../decode.cpp"
#undef main
#pragma GCC diagnostic pop

#include <cmath>
#include <utility>

using Soft = std::array<double, max_bits>;

class SumProduct {
    const TannerGraph& graph;
    const Soft& channel;
    std::vector<double> incoming, outgoing;

public:
    SumProduct(const TannerGraph& graph_, const Soft& channel_)
        : graph(graph_), channel(channel_), incoming(graph.positions.size()),
          outgoing(graph.positions.size()) {
        for (size_t edge = 0; edge < incoming.size(); ++edge) incoming[edge] = channel[graph.positions[edge]];
    }

    Soft step(double beta) {
        Soft posterior = channel;
        for (const auto& edges : graph.checks) {
            std::array<double, max_bits + 1> prefix;
            std::array<double, max_bits> probabilities;
            prefix[0] = 1;
            for (size_t i = 0; i < edges.size(); ++i) {
                probabilities[i] = std::tanh(incoming[edges[i]] * 0.5);
                prefix[i + 1] = prefix[i] * probabilities[i];
            }
            double suffix = 1;
            for (size_t i = edges.size(); i-- > 0;) {
                const double product = std::clamp(prefix[i] * suffix, -1.0 + 1e-14, 1.0 - 1e-14);
                const int edge = edges[i];
                outgoing[edge] = beta * 2 * std::atanh(product);
                posterior[graph.positions[edge]] += outgoing[edge];
                suffix *= probabilities[i];
            }
        }
        for (size_t edge = 0; edge < incoming.size(); ++edge) {
            incoming[edge] = posterior[graph.positions[edge]] - outgoing[edge];
        }
        return posterior;
    }
};

Word hard_word(const Soft& reliability, int n) {
    Word word = 0;
    for (int i = 0; i < n; ++i) {
        if (reliability[i] < 0) word |= bit(i);
    }
    return word;
}

bool osd3(const Frame& proposal, const Basis& basis, Word center, Answer& answer, int64_t deadline) {
    const auto& weights = proposal.weight;
    const auto& free = basis.free_bits;
    for (size_t i = 0; i < free.size(); ++i) {
        if (cpu_ns() >= deadline) return false;
        const Cost first_cost = weights[free[i]];
        const Word single = center ^ basis.moves[i];
        for (size_t j = i + 1; j < free.size(); ++j) {
            const Cost pair_cost = first_cost + weights[free[j]];
            if (pair_cost >= answer.value) break;
            const Word pair = single ^ basis.moves[j];
            for (size_t k = j + 1; k < free.size(); ++k) {
                if (pair_cost + weights[free[k]] >= answer.value) break;
                const Word triple = pair ^ basis.moves[k];
                ++answer.work;
                answer.consider(triple, proposal.cost(triple));
            }
        }
    }
    return true;
}

// Zhang et al., Algorithm 1, with explicit CPU staging. Orders 2 and 3
// use the offset values from Fig. 2 and rank and score by posterior LLR.
Answer modified_bp_osd(const Code& code, const TannerGraph& graph, const Frame& frame,
                       double llr_scale, int order, int64_t start, int64_t deadline) {
    if (!frame.target) return {0, 0, 0, true, true};
    Soft channel{};
    for (int i = 0; i < code.n; ++i) {
        channel[i] = (frame.hard & bit(i) ? -1 : 1) * llr_scale * frame.weight[i];
    }
    SumProduct ordinary(graph, channel);
    const int64_t bp_deadline = start + (deadline - start) * 2 / 5;
    for (int round = 0; round < 30 && cpu_ns() < bp_deadline; ++round) {
        const Word candidate = hard_word(ordinary.step(1), code.n);
        if (code.syndrome(candidate)) continue;
        const Word correction = candidate ^ frame.hard;
        const Cost channel_cost = frame.cost(correction);
        if (channel_cost * llr_scale <= 10.0) return {correction, channel_cost};
        break;
    }

    SumProduct modified(graph, channel);
    const double beta = order == 2 ? 0.6 : 0.5;
    modified.step(beta);
    const Soft reliability = modified.step(beta);
    std::vector<int> quantized(code.n);
    for (int i = 0; i < code.n; ++i) quantized[i] = std::lround(65536 * reliability[i]);
    const Frame proposal(code, quantized);
    const Basis basis(code, proposal);
    const Word center = basis.solve(proposal.target);
    Answer answer{center, proposal.cost(center)};
    answer.osd2_complete = osd2(proposal, proposal, basis, answer, deadline);
    if (order == 3 && answer.osd2_complete) {
        answer.osd2_complete = osd3(proposal, basis, center, answer, deadline);
    }
    answer.correction ^= proposal.hard ^ frame.hard;
    answer.value = frame.cost(answer.correction);
    return answer;
}

void emit_modified(const Code& code, const TannerGraph& graph, const std::vector<int>& llr,
                   Word sent, Word information, int order, double llr_scale,
                   int64_t budget, int64_t prep_charge) {
    const int64_t start = cpu_ns();
    const Frame frame(code, llr);
    const Answer answer = modified_bp_osd(code, graph, frame, llr_scale, order, start,
                                          start + budget - prep_charge - 60000);
    const Word decoded = frame.hard ^ answer.correction;
    const bool valid = !code.syndrome(decoded);
    const int64_t elapsed = cpu_ns() - start + prep_charge;
    const Word errors = sent ^ decoded;
    std::cout << "mbp" << order << ',' << elapsed << ',' << valid << ','
              << !!errors << ',' << count(errors & information) << ',' << count(errors) << ','
              << answer.value << ',' << answer.work << ',' << answer.certified << ','
              << answer.osd2_complete << '\n';
}

// A nibble table keeps candidate scoring in L1 and gives the exact
// channel-weight sum even when a correction is dense.
class CostTable {
    std::array<std::array<Cost, 16>, max_bits / 4> subset_costs{};

public:
    CostTable(const Frame& frame, int n) {
        for (int i = 0; i < (n + 3) / 4; ++i) {
            for (unsigned subset = 1; subset < 16; ++subset) {
                unsigned bit_index = __builtin_ctz(subset);
                subset_costs[i][subset] =
                    subset_costs[i][subset & (subset - 1)] + frame.weight[4 * i + bit_index];
            }
        }
    }

    Cost operator()(Word correction) const {
        Cost cost = 0;
        for (size_t block = 0; correction; ++block, correction >>= 4) {
            cost += subset_costs[block][static_cast<unsigned>(correction) & 15];
        }
        return cost;
    }
    template<size_t offset, size_t... i>
    Cost half(uint64_t correction, std::index_sequence<i...>) const {
        return (subset_costs[offset + i][(correction >> (4 * i)) & 15] + ...);
    }

    Cost dense(Word correction) const {
        return half<0>(correction, std::make_index_sequence<16>{}) +
               half<16>(correction >> 64, std::make_index_sequence<16>{});
    }

};

Answer fast_osd2(const Frame& frame, const Basis& basis, int n, int64_t deadline) {
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    const CostTable cost(frame, n);
    for (size_t i = 0; i < basis.moves.size(); ++i) {
        const Cost single_cost = frame.weight[basis.free_bits[i]];
        if (single_cost >= best.value) break;
        if (cpu_ns() >= deadline) return best;
        const Word single = center ^ basis.moves[i];
        ++best.work;
        best.consider(single, cost(single));
        for (size_t j = i + 1; j < basis.moves.size(); ++j) {
            if (single_cost + frame.weight[basis.free_bits[j]] >= best.value) break;
            const Word pair = single ^ basis.moves[j];
            ++best.work;
            best.consider(pair, cost(pair));
        }
    }
    best.osd2_complete = true;
    best.certified = !best.value || basis.moves.size() <= 2;
    return best;
}

// Extend the exact order-two neighborhood with triples in increasing
// logistic weight. Actual LLR cost still decides the incumbent.
Answer ordered_triples(const Frame& frame, const Basis& basis, int n, int64_t deadline) {
    Answer best = fast_osd2(frame, basis, n, deadline);
    if (!best.osd2_complete || best.certified) return best;
    const CostTable cost(frame, n);
    const Word center = basis.solve(frame.target);
    const int k = basis.moves.size();
    for (int sum = 3; sum <= 3 * k - 6; ++sum) {
        if (cpu_ns() >= deadline) break;
        for (int a = 0; a < k && 3 * a + 3 <= sum; ++a) {
            const Cost first_cost = frame.weight[basis.free_bits[a]];
            const Word single = center ^ basis.moves[a];
            const int begin = std::max(a + 1, sum - a - (k - 1));
            const int end = (sum - a - 1) / 2;
            for (int b = begin; b <= end; ++b) {
                const int c = sum - a - b;
                const Cost lower = first_cost + frame.weight[basis.free_bits[b]]
                                              + frame.weight[basis.free_bits[c]];
                if (lower >= best.value) continue;
                const Word triple = single ^ basis.moves[b] ^ basis.moves[c];
                ++best.work;
                best.consider(triple, cost(triple));
            }
        }
    }
    return best;
}

// Merge pair and triple rank-sum shells so low-rank triples can
// compete with late pairs. Single flips are cheap enough to visit first.
Answer interleaved_osd(const Frame& frame, const Basis& basis, int n, int64_t deadline) {
    constexpr int triple_penalty = 8;
    const int k = basis.moves.size();
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    const CostTable cost(frame, n);
    std::array<Cost, max_bits> weights;
    for (int i = 0; i < k; ++i) {
        weights[i] = frame.weight[basis.free_bits[i]];
        if (weights[i] >= best.value) continue;
        const Word single = center ^ basis.moves[i];
        ++best.work;
        best.consider(single, cost(single));
    }
    for (int priority = 1; priority <= 3 * k - 6 + triple_penalty; ++priority) {
        if (cpu_ns() >= deadline) return best;
        const int pair_begin = std::max(0, priority - k + 1);
        const int pair_end = (priority - 1) / 2;
        for (int a = pair_begin; a <= pair_end; ++a) {
            const int b = priority - a;
            if (weights[a] + weights[b] >= best.value) continue;
            const Word pair = center ^ basis.moves[a] ^ basis.moves[b];
            ++best.work;
            best.consider(pair, cost(pair));
        }
        best.osd2_complete = priority >= 2 * k - 3;
        const int sum = priority - triple_penalty;
        for (int a = 0; a < k && 3 * a + 3 <= sum; ++a) {
            const Cost first_cost = weights[a];
            const Word single = center ^ basis.moves[a];
            const int begin = std::max(a + 1, sum - a - k + 1);
            const int end = (sum - a - 1) / 2;
            for (int b = begin; b <= end; ++b) {
                const int c = sum - a - b;
                if (first_cost + weights[b] + weights[c] >= best.value) continue;
                const Word triple = single ^ basis.moves[b] ^ basis.moves[c];
                ++best.work;
                best.consider(triple, cost(triple));
            }
        }
    }
    best.certified = !best.value || k <= 3;
    return best;
}

struct PairExtension {
    Cost cost;
    size_t first, second;

    bool operator<(const PairExtension& other) const { return cost < other.cost; }
};

Answer guided_pairs(const Frame& frame, const Basis& basis, int n, int64_t deadline,
                    bool extend) {
    constexpr size_t beam_width = 16;
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    const CostTable cost(frame, n);
    std::array<PairExtension, beam_width> beam;
    size_t beam_size = 0;
    for (size_t i = 0; i < basis.moves.size(); ++i) {
        const Cost single_cost = frame.weight[basis.free_bits[i]];
        if (single_cost >= best.value) break;
        if (cpu_ns() >= deadline) return best;
        const Word single = center ^ basis.moves[i];
        ++best.work;
        best.consider(single, cost.dense(single));
        for (size_t j = i + 1; j < basis.moves.size(); ++j) {
            if (single_cost + frame.weight[basis.free_bits[j]] >= best.value) break;
            const Word pair = single ^ basis.moves[j];
            const Cost pair_cost = cost.dense(pair);
            ++best.work;
            best.consider(pair, pair_cost);
            if (!extend) continue;
            if (beam_size < beam_width) {
                beam[beam_size++] = {pair_cost, i, j};
                std::push_heap(beam.begin(), beam.begin() + beam_size);
            } else if (pair_cost < beam.front().cost) {
                std::pop_heap(beam.begin(), beam.end());
                beam.back() = {pair_cost, i, j};
                std::push_heap(beam.begin(), beam.end());
            }
        }
    }
    best.osd2_complete = true;
    best.certified = !best.value || basis.moves.size() <= 2;
    if (!extend || best.certified) return best;

    std::sort_heap(beam.begin(), beam.begin() + beam_size);
    std::array<Word, max_bits> extensions_seen{};
    for (size_t p = 0; p < beam_size; ++p) {
        if (cpu_ns() >= deadline) break;
        const auto [pair_cost, i, j] = beam[p];
        const Cost paid = frame.weight[basis.free_bits[i]] + frame.weight[basis.free_bits[j]];
        const Word pair = center ^ basis.moves[i] ^ basis.moves[j];
        const Word previous = extensions_seen[i] | extensions_seen[j];
        for (size_t k = 0; k < basis.moves.size(); ++k) {
            if (paid + frame.weight[basis.free_bits[k]] >= best.value) break;
            if (k == i || k == j || (previous & bit(k))) continue;
            const Word triple = pair ^ basis.moves[k];
            ++best.work;
            best.consider(triple, cost.dense(triple));
        }
        // An extension from another retained pair repeats this triple
        // precisely when it contains both indices of the processed pair.
        extensions_seen[i] |= bit(j);
        extensions_seen[j] |= bit(i);
    }
    return best;
}

class QuantizedBound {
    static constexpr int bits = 4;
    std::array<Word, bits> masks{};
    Cost step;

public:
    QuantizedBound(const Frame& frame, int n) {
        const Cost maximum = *std::max_element(frame.weight.begin(), frame.weight.begin() + n);
        step = std::max(Cost{1}, (maximum + 14) / 15);
        for (int i = 0; i < n; ++i) {
            const Cost weight = frame.weight[i] / step;
            for (int b = 0; b < bits; ++b) {
                if (weight & (1 << b)) masks[b] |= bit(i);
            }
        }
    }

    Cost operator()(Word correction) const {
        return step * (count(correction & masks[0]) + 2 * count(correction & masks[1]) +
                       4 * count(correction & masks[2]) + 8 * count(correction & masks[3]));
    }
};

using TripleSearch = void (*)(const Frame&, const Basis&, Word, const CostTable&,
                              const QuantizedBound&, int64_t, Answer&);

Answer bounded_osd(const Frame& frame, const Basis& basis, int n, int64_t deadline, bool triples, double adaptive_scale = 0, int extension_gate = 16,
                   bool cap_triples = false, TripleSearch alternate = nullptr,
                   const Answer* incumbent = nullptr) {
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    if (incumbent) best.consider(incumbent->correction, incumbent->value);
    const int order_zero_gate = cap_triples ? 14 : 10;
    if (adaptive_scale > 0 && best.value * adaptive_scale <= order_zero_gate) return best;
    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    const auto& free = basis.free_bits;
    const int k = free.size();
    auto consider = [&](Word correction) {
        if (lower(correction) >= best.value) return;
        ++best.work;
        best.consider(correction, cost.dense(correction));
    };
    for (int i = 0; i < k; ++i) {
        const Cost single_cost = frame.weight[free[i]];
        if (single_cost >= best.value) break;
        if ((!alternate || (i % 4 == 0)) && cpu_ns() >= deadline) return best;
        const Word single = center ^ basis.moves[i];
        consider(single);
        for (int j = i + 1; j < k; ++j) {
            if (single_cost + frame.weight[free[j]] >= best.value) break;
            consider(single ^ basis.moves[j]);
        }
    }
    best.osd2_complete = true;
    best.certified = !best.value || k <= 2;
    if (!triples || best.certified) return best;
    if (adaptive_scale > 0 && best.value * adaptive_scale <= extension_gate) return best;
    if (cap_triples && (k < 3 ||
        frame.weight[free[0]] + frame.weight[free[1]] + frame.weight[free[2]] >= best.value)) {
        return best;
    }
    if (alternate) {
        alternate(frame, basis, center, cost, lower, std::min(deadline, cpu_ns() + 32000), best);
        return best;
    }
    const int max_rank_sum = cap_triples ? std::min(72, 3 * k - 6) : 3 * k - 6;
    const int64_t triple_deadline = cap_triples ? std::min(deadline, cpu_ns() + 50000) : deadline;
    for (int sum = 3; sum <= max_rank_sum; ++sum) {
        if (cpu_ns() >= triple_deadline) return best;
        for (int i = 0; i < k && 3 * i + 3 <= sum; ++i) {
            const Word single = center ^ basis.moves[i];
            const Cost single_cost = frame.weight[free[i]];
            const int begin = std::max(i + 1, sum - i - k + 1);
            const int end = (sum - i - 1) / 2;
            for (int j = begin; j <= end; ++j) {
                const int l = sum - i - j;
                if (single_cost + frame.weight[free[j]] + frame.weight[free[l]] >= best.value) continue;
                consider(single ^ basis.moves[j] ^ basis.moves[l]);
            }
        }
    }
    best.certified = k <= 3;
    return best;
}

void emit_fast(const Code& code, const std::vector<int>& llr, Word sent, Word information,
               int64_t budget, int64_t prep_charge, int search = 0, double llr_scale = 0) {
    const int64_t start = cpu_ns();
    const Frame frame(code, llr);
    Answer answer{0, 0, 0, true, true};
    if (frame.target) {
        const Basis basis(code, frame);
        const int64_t deadline = start + budget - prep_charge - 60000;
        if (search >= 7) {
            const int extension_gate = search == 7 ? 16 : 32;
            const bool cap_triples = search == 8;
            const int64_t search_deadline = cap_triples ? std::min(deadline, start + 255000) : deadline;
            answer = bounded_osd(frame, basis, code.n, search_deadline, true, llr_scale,
                                 extension_gate, cap_triples);
        }
        else if (search >= 5) answer = bounded_osd(frame, basis, code.n, deadline, search == 5);
        else if (search >= 3) answer = guided_pairs(frame, basis, code.n, deadline, search == 3);
        else if (search == 2) answer = interleaved_osd(frame, basis, code.n, deadline);
        else if (search == 1) answer = ordered_triples(frame, basis, code.n, deadline);
        else answer = fast_osd2(frame, basis, code.n, deadline);
    }
    const Word decoded = frame.hard ^ answer.correction;
    bool valid = true;
    for (Word row : code.checks) valid &= !parity(row & decoded);
    const int64_t elapsed = cpu_ns() - start + prep_charge;
    const Word errors = sent ^ decoded;
    constexpr const char* labels[] = {"fast_osd2", "triples", "interleaved", "guided", "dense_osd2", "bounded_triples", "bounded_osd2", "adaptive_triples", "gated_triples"};
    std::cout << labels[search] << ',' << elapsed << ',' << valid << ','
              << !!errors << ',' << count(errors & information) << ',' << count(errors) << ','
              << answer.value << ',' << answer.work << ',' << answer.certified << ','
              << answer.osd2_complete << '\n';
}

#ifndef UCUP_FRONTIER
int main(int argc, char** argv) {
    const bool include_fast = argc == 2 && std::string(argv[1]) == "--fast";
    const bool compare_triples = argc == 2 && std::string(argv[1]) == "--triples";
    const bool compare_interleaved = argc == 2 && std::string(argv[1]) == "--interleaved";
    const bool compare_guided = argc == 2 && std::string(argv[1]) == "--guided";
    const bool compare_bounded = argc == 2 && std::string(argv[1]) == "--bounded";
    const bool compare_gated = argc == 2 && std::string(argv[1]) == "--gated";
    const bool compare_adaptive = compare_gated || (argc == 2 && std::string(argv[1]) == "--adaptive");
    if (argc != 1 && !compare_adaptive && !include_fast && !compare_triples && !compare_interleaved && !compare_guided && !compare_bounded) return 1;
    const int arms = compare_adaptive ? 2 : compare_guided || compare_bounded ? 3 : (compare_triples || compare_interleaved ? 2 : (include_fast ? 4 : 3));
    int n, rows, frames;
    int64_t budget;
    std::string input;
    double llr_scale;
    if (!(std::cin >> n >> rows >> frames >> budget >> input >> llr_scale) || n < 1 ||
        n > max_bits || rows < 1 || rows > 64 || frames < 1 || budget < 65000 ||
        !(llr_scale > 0) || llr_scale > 1) return 1;
    const Word information = parse_word(input);
    std::vector<Word> checks;
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> input)) return 1;
        checks.push_back(parse_word(input));
    }
    const int64_t start = cpu_ns();
    const Code code(n, checks);
    const int64_t code_cpu = cpu_ns() - start;
    const int64_t graph_start = cpu_ns();
    const TannerGraph graph(code);
    const int64_t charge = (cpu_ns() - graph_start + code_cpu + frames - 1) / frames;
    const int64_t fast_charge = (code_cpu + frames - 1) / frames;
    std::cout << "arm,cpu_ns,valid,frame_error,info_errors,bit_errors,objective,work,certified,osd2_complete\n";
    std::vector<int> llr(n);
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word sent = parse_word(input);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (int j = 0; j < arms; ++j) {
            const int arm = (i + j) % arms;
            if (compare_adaptive) {
                const int mode = arm == 0 ? (compare_gated ? 8 : 7) : 6;
                emit_fast(code, llr, sent, information, budget, fast_charge, mode, llr_scale);
            } else if (compare_bounded) {
                constexpr int modes[] = {5, 6, 4};
                emit_fast(code, llr, sent, information, budget, fast_charge, modes[arm]);
            } else if (compare_guided) {
                constexpr int modes[] = {3, 0, 4};
                emit_fast(code, llr, sent, information, budget, fast_charge, modes[arm]);
            } else if (compare_triples || compare_interleaved) {
                const int search = arm == 0 ? (compare_interleaved ? 2 : 1) : 0;
                emit_fast(code, llr, sent, information, budget, fast_charge, search);
            }
            else if (arm == 0) emit(code, graph, llr, sent, information, Arm::hybrid, budget, charge);
            else if (arm == 3) emit_fast(code, llr, sent, information, budget, fast_charge);
            else emit_modified(code, graph, llr, sent, information, arm + 1, llr_scale, budget, charge);
        }
    }
}

#endif
