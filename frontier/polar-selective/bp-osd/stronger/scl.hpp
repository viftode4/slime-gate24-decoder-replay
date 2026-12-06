#pragma once

// Min-sum LLR SCL, with rate-zero and repetition constituent shortcuts.
template<int List, bool Constrained = false>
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
        bool one;
    };

    std::array<Path, List> paths;
    std::array<unsigned, List> active{0};
    unsigned size = 1;
    const std::vector<int>& channel;
    const Word information;
    const int64_t deadline;
    const Word* rules;
    unsigned nodes = 0;

    static Word mask(int length) {
        return length == max_bits ? ~Word{0} : bit(length) - 1;
    }

    const int* llr(const Path& path, int length) const {
        return length == int(channel.size()) ? channel.data() : path.alpha.data() + length - 1;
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
            branches[2 * i] = {zero, id, false};
            branches[2 * i + 1] = {one, id, true};
        }
        const unsigned keep = std::min<unsigned>(2 * size, List);
        if (keep < 2 * size) {
            std::nth_element(branches.begin(), branches.begin() + keep, branches.begin() + 2 * size,
                             [](const Branch& a, const Branch& b) {
                                 return std::tie(a.metric, a.parent, a.one) <
                                        std::tie(b.metric, b.parent, b.one);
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
            paths[id].beta = branch.one ? mask(length) : 0;
            if constexpr (Constrained) {
                const Word position = bit(offset + length - 1);
                paths[id].decisions = (paths[id].decisions & ~position) |
                                      (branch.one ? position : 0);
            }
        }
        size = keep;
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
    PolarList(const std::vector<int>& llr, Word allowed, int64_t end, const Word* constraints = nullptr)
        : channel(llr), information(allowed), deadline(end), rules(constraints) {}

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
