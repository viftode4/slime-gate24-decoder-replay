#pragma once

// Exact candidate sets for small generic polar constituents, built once per code.
struct SmallPolarNodes {
    struct Leaf {
        std::array<unsigned, 16> words{};
        unsigned size = 0;
    };
    struct SystematicNode {
        std::array<unsigned, 10> positions{};
        std::array<Word, 10> moves{};
        unsigned size = 0;
    };
    std::array<Leaf, max_bits> tree{};
    std::array<SystematicNode, max_bits> systematic{};

    SmallPolarNodes(int n, Word information) {
        for (int length : {4, 8}) {
            if (length > n) continue;
            for (int offset = 0; offset < n; offset += length) {
                const auto enabled = unsigned(information >> offset) & ((1u << length) - 1);
                const int dimension = __builtin_popcount(enabled);
                if (dimension < 2 || dimension > 4) continue;
                Leaf& leaf = tree[(n + offset) / length];
                leaf.size = 1;
                for (int i = 0; i < length; ++i) {
                    if (!(enabled & (1u << i))) continue;
                    unsigned generator = 0;
                    for (int j = i; ; j = (j - 1) & i) {
                        generator |= 1u << j;
                        if (!j) break;
                    }
                    for (unsigned j = 0; j < leaf.size; ++j)
                        leaf.words[j + leaf.size] = leaf.words[j] ^ generator;
                    leaf.size *= 2;
                }
            }
        }
        for (int length : {4, 8, 16}) {
            if (length > n) continue;
            for (int offset = 0; offset < n; offset += length) {
                unsigned enabled = unsigned(information >> offset) & ((1u << length) - 1);
                const int dimension = __builtin_popcount(enabled);
                if (dimension < 2 || dimension > 10) continue;
                auto& node = systematic[(n + offset) / length];
                for (; enabled; enabled &= enabled - 1) {
                    const unsigned i = __builtin_ctz(enabled);
                    Word generator = 0;
                    for (unsigned j = i; ; j = (j - 1) & i) {
                        generator |= bit(j);
                        if (!j) break;
                    }
                    // A polar row has zeros to the right of its own index.
                    for (unsigned j = 0; j < node.size; ++j)
                        if (generator & bit(node.positions[j])) generator ^= node.moves[j];
                    node.positions[node.size] = i;
                    node.moves[node.size++] = generator;
                }
            }
        }
    }
};

// Min-sum LLR SCL, with rate-zero and repetition constituent shortcuts.
template<int List, bool Constrained = false, int Fast = 0>
class PolarList {
    struct Path {
        // Packed levels of the current SC recursion. The root LLRs are shared.
        std::array<int, max_bits - 1> alpha{};
        std::array<Word, 8> left{};
        Word beta = 0;
        Word decisions = 0;
        Cost metric = 0;
    };
    struct Branch {
        Cost metric;
        unsigned parent;
        Word word;
    };

    std::array<Path, List> paths;
    std::array<unsigned, List> active{0};
    unsigned size = 1;
    const std::vector<int>& channel;
    const Word information;
    const int64_t deadline;
    const Word* rules;
    const SmallPolarNodes* constituents;
    unsigned nodes = 0;

    static Word mask(int length) {
        return length == max_bits ? ~Word{0} : bit(length) - 1;
    }

    const int* llr(const Path& path, int length) const {
        return length == int(channel.size()) ? channel.data() : path.alpha.data() + length - 1;
    }

    template<size_t N>
    void select(std::array<Branch, N>& branches, unsigned count, int last_position) {
        const unsigned keep = std::min<unsigned>(count, List);
        if (keep < count) {
            std::nth_element(branches.begin(), branches.begin() + keep, branches.begin() + count,
                             [](const Branch& a, const Branch& b) {
                                 return std::tie(a.metric, a.parent, a.word) <
                                        std::tie(b.metric, b.parent, b.word);
                             });
        }
        std::array<bool, List> used{};
        for (unsigned i = 0; i < keep; ++i) used[branches[i].parent] = true;
        std::array<bool, List> assigned{};
        unsigned free = 0;
        // A surviving parent keeps its slot. Only duplicated parents copy history.
        for (unsigned i = 0; i < keep; ++i) {
            const Branch& branch = branches[i];
            unsigned id = branch.parent;
            if (assigned[id]) {
                while (used[free]) ++free;
                paths[free] = paths[id];
                used[free] = true;
                id = free;
            }
            assigned[branch.parent] = true;
            active[i] = id;
            paths[id].metric = branch.metric;
            paths[id].beta = branch.word;
            if constexpr (Constrained) {
                const Word position = bit(last_position);
                paths[id].decisions = (paths[id].decisions & ~position) |
                                      (branch.word ? position : 0);
            }
        }
        size = keep;
    }

    void repetition(int offset, int length) {
        std::array<Branch, 2 * List> branches;
        for (unsigned i = 0; i < size; ++i) {
            const unsigned id = active[i];
            const Path& path = paths[id];
            const int* alpha = llr(path, length);
            Cost zero = path.metric;
            Cost one = path.metric;
            for (int j = 0; j < length; ++j) {
                zero += std::max(0, -alpha[j]);
                one += std::max(0, alpha[j]);
            }
            branches[2 * i] = {zero, id, 0};
            branches[2 * i + 1] = {one, id, mask(length)};
        }
        select(branches, 2 * size, offset + length - 1);
    }

    void high_rate(int length, bool spc) {
        static_assert(List == 4 && !Constrained);
        std::array<Branch, 4 * List> branches;
        const int needed = spc ? 4 : 3;
        for (unsigned i = 0; i < size; ++i) {
            const unsigned id = active[i];
            const Path& path = paths[id];
            const int* alpha = llr(path, length);
            std::array<int, 4> weights;
            weights.fill(std::numeric_limits<int>::max());
            std::array<Word, 4> flips{};
            Word hard = 0;
            for (int j = 0; j < length; ++j) {
                if (alpha[j] < 0) hard |= bit(j);
                const int magnitude = std::abs(alpha[j]);
                for (int k = 0; k < needed; ++k) {
                    if (magnitude >= weights[k]) continue;
                    for (int h = needed - 1; h > k; --h) {
                        weights[h] = weights[h - 1];
                        flips[h] = flips[h - 1];
                    }
                    weights[k] = magnitude;
                    flips[k] = bit(j);
                    break;
                }
            }
            Branch* out = branches.data() + 4 * i;
            const auto emit = [&](int index, Cost cost, Word flip) {
                out[index] = {path.metric + cost, id, hard ^ flip};
            };
            const Cost a = weights[0], b = weights[1], c = weights[2], d = weights[3];
            if (spc && parity(hard)) {
                emit(0, a, flips[0]);
                emit(1, b, flips[1]);
                emit(2, c, flips[2]);
                if (d <= a + b + c) emit(3, d, flips[3]);
                else emit(3, a + b + c, flips[0] | flips[1] | flips[2]);
            } else if (spc) {
                emit(0, 0, 0);
                emit(1, a + b, flips[0] | flips[1]);
                emit(2, a + c, flips[0] | flips[2]);
                if (a + d <= b + c) emit(3, a + d, flips[0] | flips[3]);
                else emit(3, b + c, flips[1] | flips[2]);
            } else {
                emit(0, 0, 0);
                emit(1, a, flips[0]);
                emit(2, b, flips[1]);
                if (c <= a + b) emit(3, c, flips[2]);
                else emit(3, a + b, flips[0] | flips[1]);
            }
        }
        select(branches, 4 * size, 0);
    }

    void small_node(int length, const SmallPolarNodes::Leaf& leaf) {
        std::array<Branch, 16 * List> branches;
        unsigned written = 0;
        for (unsigned i = 0; i < size; ++i) {
            const unsigned id = active[i];
            const Path& path = paths[id];
            const int* alpha = llr(path, length);
            unsigned hard = 0;
            for (int j = 0; j < length; ++j)
                if (alpha[j] < 0) hard |= 1u << j;
            for (unsigned w = 0; w < leaf.size; ++w) {
                Cost metric = path.metric;
                const unsigned word = leaf.words[w];
                for (unsigned error = word ^ hard; error; error &= error - 1)
                    metric += std::abs(alpha[__builtin_ctz(error)]);
                branches[written++] = {metric, id, word};
            }
        }
        select(branches, written, 0);
    }

    template<bool Shared>
    bool gcd_node(int length, const SmallPolarNodes::SystematicNode& node) {
        static_assert(List == 4 && !Constrained);
        std::array<Branch, List * List> branches;
        constexpr auto infinity = std::numeric_limits<Cost>::max();
        std::array<Branch, List> best;
        auto incoming = active;
        if constexpr (Shared) {
            for (auto& branch : best) branch = {infinity, 0, 0};
            for (unsigned i = 1; i < List && i < size; ++i) {
                const unsigned parent = incoming[i];
                unsigned j = i;
                while (j > 0) {
                    const unsigned previous = incoming[j - 1];
                    if (std::tie(paths[previous].metric, previous) <=
                        std::tie(paths[parent].metric, parent)) break;
                    incoming[j--] = previous;
                }
                incoming[j] = parent;
            }
        }
        for (unsigned i = 0; i < size; ++i) {
            const unsigned id = incoming[i];
            const Path& path = paths[id];
            if constexpr (Shared) {
                if (path.metric >= best.back().metric) break;
            } else {
                for (auto& branch : best) branch = {infinity, id, 0};
            }
            const int* alpha = llr(path, length);
            std::array<Cost, 16> weights;
            Word hard = 0;
            for (int j = 0; j < length; ++j) {
                weights[j] = std::abs(Cost{alpha[j]});
                if (alpha[j] < 0) hard |= bit(j);
            }
            Word center = 0;
            std::array<unsigned, 10> order;
            for (unsigned j = 0; j < node.size; ++j) {
                order[j] = j;
                if (hard & bit(node.positions[j])) center ^= node.moves[j];
            }
            std::sort(order.begin(), order.begin() + node.size, [&](unsigned a, unsigned b) {
                return weights[node.positions[a]] < weights[node.positions[b]];
            });
            const auto consider = [&](Word word) {
                Cost metric = path.metric;
                for (Word errors = word ^ hard; errors; errors &= errors - 1)
                    metric += weights[first(errors)];
                for (unsigned j = 0; j < List; ++j) {
                    if (metric >= best[j].metric) continue;
                    for (unsigned k = List - 1; k > j; --k) best[k] = best[k - 1];
                    best[j] = {metric, id, word};
                    break;
                }
            };
            consider(center);
            std::priority_queue<Guess, std::vector<Guess>, std::greater<Guess>> queue;
            queue.push({weights[node.positions[order[0]]], 0, center ^ node.moves[order[0]]});
            unsigned popped = 0;
            const auto useful = [&](Cost partial) { return path.metric + partial < best.back().metric; };
            while (!queue.empty() && useful(queue.top().partial)) {
                if ((popped++ % 16 == 0) && cpu_ns() >= deadline) return false;
                const Guess current = queue.top();
                queue.pop();
                consider(current.correction);
                const size_t next = current.last + 1;
                if (next == node.size) continue;
                const Cost added = current.partial + weights[node.positions[order[next]]];
                const Cost shifted = added - weights[node.positions[order[current.last]]];
                const Word extended = current.correction ^ node.moves[order[next]];
                if (useful(shifted))
                    queue.push({shifted, next, extended ^ node.moves[order[current.last]]});
                if (useful(added)) queue.push({added, next, extended});
            }
            if constexpr (!Shared)
                std::copy(best.begin(), best.end(), branches.begin() + i * List);
        }
        if constexpr (Shared) select(best, List, 0);
        else select(branches, List * size, 0);
        return true;
    }

    bool visit(int offset, int length, unsigned depth) {
        if ((++nodes % 16 == 1) && cpu_ns() >= deadline) return false;
        const Word enabled = (information >> offset) & mask(length);
        if (!enabled) {
            for (unsigned i = 0; i < size; ++i) {
                Path& path = paths[active[i]];
                const int* alpha = llr(path, length);
                for (int j = 0; j < length; ++j) path.metric += std::max(0, -alpha[j]);
                path.beta = 0;
            }
            return true;
        }
        if (enabled == bit(length - 1)) {
            if constexpr (Constrained) {
                if (const Word rule = rules[offset + length - 1]) {
                    for (unsigned i = 0; i < size; ++i) {
                        Path& path = paths[active[i]];
                        const bool one = parity(path.decisions & rule);
                        const int* alpha = llr(path, length);
                        for (int j = 0; j < length; ++j)
                            path.metric += std::max(0, one ? alpha[j] : -alpha[j]);
                        path.beta = one ? mask(length) : 0;
                        if (one) path.decisions |= bit(offset + length - 1);
                    }
                    return true;
                }
            }
            repetition(offset, length);
            return true;
        }
        if constexpr (Fast > 0) {
            const bool spc = enabled == (mask(length) ^ 1);
            if (length >= 4 && (spc || enabled == mask(length))) {
                high_rate(length, spc);
                return true;
            }
        }
        if constexpr (Fast >= 3) {
            if (length == 4 || length == 8 || length == 16) {
                const auto& node = constituents->systematic[(int(channel.size()) + offset) / length];
                if (node.size) return gcd_node<(Fast == 4)>(length, node);
            }
        }
        if constexpr (Fast == 2) {
            if (length == 4 || length == 8) {
                const auto& leaf = constituents->tree[(int(channel.size()) + offset) / length];
                if (leaf.size) {
                    small_node(length, leaf);
                    return true;
                }
            }
        }
        const int half = length / 2;
        for (unsigned i = 0; i < size; ++i) {
            Path& path = paths[active[i]];
            const int* alpha = llr(path, length);
            int* branch = path.alpha.data() + half - 1;
            for (int j = 0; j < half; ++j) {
                const int a = alpha[j], b = alpha[j + half];
                const int magnitude = std::min(std::abs(a), std::abs(b));
                branch[j] = (a < 0) != (b < 0) ? -magnitude : magnitude;
            }
        }
        if (!visit(offset, half, depth + 1)) return false;
        for (unsigned i = 0; i < size; ++i) {
            Path& path = paths[active[i]];
            const int* alpha = llr(path, length);
            int* branch = path.alpha.data() + half - 1;
            path.left[depth] = path.beta;
            for (int j = 0; j < half; ++j)
                branch[j] = alpha[j + half] + ((path.beta & bit(j)) ? -alpha[j] : alpha[j]);
        }
        if (!visit(offset + half, half, depth + 1)) return false;
        for (unsigned i = 0; i < size; ++i) {
            Path& path = paths[active[i]];
            path.beta = (path.left[depth] ^ path.beta) | (path.beta << half);
        }
        return true;
    }

public:
    PolarList(const std::vector<int>& llr, Word allowed, int64_t end, const Word* constraints = nullptr,
              const SmallPolarNodes* leaves = nullptr)
        : channel(llr), information(allowed), deadline(end), rules(constraints), constituents(leaves) {}

    Answer decode(const Code& code, Word hard, int frozen_rows, bool erasure = false,
                  Cost* runner_up = nullptr) {
        const auto fallback = [&] {
            if (erasure) return Answer{hard, 0, nodes};
            const Frame frame(code, channel);
            const Word word = Basis(code, frame).solve(frame.target);
            return Answer{word, frame.cost(word), nodes};
        };
        if (!visit(0, code.n, 0)) return fallback();
        const auto cost = [&](Word correction) {
            Cost value = 0;
            for (; correction; correction &= correction - 1)
                value += std::abs(Cost{channel[first(correction)]});
            return value;
        };
        Answer best{0, std::numeric_limits<Cost>::max(), nodes};
        for (unsigned i = 0; i < size; ++i) {
            const Word word = paths[active[i]].beta;
            bool passes_crc = true;
            if constexpr (!Constrained) {
                for (size_t row = frozen_rows; row < code.checks.size(); ++row)
                    passes_crc &= !parity(word & code.checks[row]);
            }
            if (passes_crc) {
                const Cost value = cost(word ^ hard);
                if (runner_up) *runner_up = std::min(*runner_up, std::max(best.value, value));
                best.consider(word ^ hard, value);
            }
        }
        if (best.value == std::numeric_limits<Cost>::max()) {
            best = fallback();
        } else {
            best.certified = true; // A surviving list path passed all checks.
        }
        best.osd2_complete = true; // The list finished, even when it yielded no CRC-valid path.
        return best;
    }
};
