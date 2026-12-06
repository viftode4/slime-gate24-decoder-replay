#pragma once

// Rapp et al. (arXiv:2607.12147), Sec. III, generalized syndrome
// segmentation with up to three tree rows and the optional evenness row.
// Use either global one-line ORB weights or the paper's segment-local ranks.
// Deterministic balance search replaces the paper's random full row mixing.
// Deadline-bounded rank-bucket DFS with a suffix DP replaces 2D Landslide.
template<int max_tree_rows = 2, bool local_ranks = false>
class SegmentedOrb {
    static_assert(max_tree_rows == 2 || max_tree_rows == 3);
    static constexpr int max_states = 2 << max_tree_rows;
    static constexpr Cost infinity = std::numeric_limits<Cost>::max() / 4;
    Word live_;
    std::array<Word, max_tree_rows> rows_{};
    int tree_rows_ = 0;
    bool even_ = false;
    std::array<unsigned char, max_bits> effect_{};

    static int balance(Word live, Word first_row, Word second_row) {
        const int group[] = {count(live & ~(first_row | second_row)),
                             count(first_row & ~second_row), count(second_row & ~first_row),
                             count(first_row & second_row)};
        return *std::min_element(group, group + 4);
    }

    // Solve the syndrome in the same least-reliable-first order as Basis,
    // excluding coordinates made known by shortening.
    static Word order_zero(Syndrome syndrome, const Code& code,
                           const std::array<int, max_bits>& order, int length) {
        std::array<Syndrome, 64> image{};
        std::array<Word, 64> preimage{};
        for (int i = 0; i < length && syndrome; ++i) {
            const int coordinate = order[i];
            Syndrome s = code.column[coordinate];
            Word x = bit(coordinate);
            while (s) {
                const int pivot = 63 - __builtin_clzll(s);
                if (!image[pivot]) {
                    image[pivot] = s;
                    preimage[pivot] = x;
                    break;
                }
                s ^= image[pivot];
                x ^= preimage[pivot];
            }
        }
        Word correction = 0;
        while (syndrome) {
            const int pivot = 63 - __builtin_clzll(syndrome);
            if (!image[pivot]) throw std::runtime_error("inconsistent segmented ORB syndrome");
            syndrome ^= image[pivot];
            correction ^= preimage[pivot];
        }
        return correction;
    }

public:
    SegmentedOrb(const Code& code, Word fixed_zero) : live_(code.all & ~fixed_zero) {
        std::array<Word, max_bits> echelon{};
        std::vector<Word> independent;
        for (Word check : code.checks) {
            const Word row = check & live_;
            Word remaining = row;
            while (remaining) {
                const int pivot = first(remaining);
                if (!echelon[pivot]) {
                    echelon[pivot] = remaining;
                    independent.push_back(row);
                    break;
                }
                remaining ^= echelon[pivot];
            }
        }
        Word residual = live_;
        while (residual && echelon[first(residual)]) residual ^= echelon[first(residual)];
        even_ = live_ && !residual;

        std::vector<Word> choices = independent;
        // Bounded reproducible sample of the row span, built once per code.
        uint64_t mixer = 0x6a09e667f3bcc909ULL;
        for (int i = 0; i < 96 && !independent.empty(); ++i) {
            mixer ^= mixer << 13;
            mixer ^= mixer >> 7;
            mixer ^= mixer << 17;
            Word mixed = 0;
            for (size_t j = 0; j < independent.size(); ++j) {
                if (mixer & (uint64_t{1} << j)) mixed ^= independent[j];
            }
            if (mixed && mixed != live_) choices.push_back(mixed);
        }
        int best_single = 0;
        int best_pair = 0;
        Word single = 0;
        for (size_t i = 0; i < choices.size(); ++i) {
            const Word a = choices[i];
            const int split = std::min(count(a), count(live_ & ~a));
            if (split > best_single) {
                best_single = split;
                single = a;
            }
            for (size_t j = 0; j < i; ++j) {
                const Word b = choices[j];
                const int score = balance(live_, a, b);
                if (score > best_pair) {
                    best_pair = score;
                    rows_[0] = a;
                    rows_[1] = b;
                }
            }
        }
        if (best_pair) {
            tree_rows_ = 2;
            if constexpr (max_tree_rows == 3) {
                std::pair<int, int> best_split{};
                for (Word choice : choices) {
                    const Word a = rows_[0], b = rows_[1];
                    const Word groups[] = {live_ & ~(a | b), a & ~b, b & ~a, a & b};
                    int smallest = max_bits, largest = 0;
                    for (Word group : groups) {
                        const int left = count(group & choice);
                        const int right = count(group & ~choice);
                        smallest = std::min({smallest, left, right});
                        largest = std::max({largest, left, right});
                    }
                    if (smallest && std::pair{smallest, -largest} > best_split) {
                        best_split = {smallest, -largest};
                        rows_[2] = choice;
                        tree_rows_ = 3;
                    }
                }
            }
        } else if (best_single) {
            rows_[0] = single;
            tree_rows_ = 1;
        }
        const int segment_count = 1 << tree_rows_;
        for (int i = 0; i < code.n; ++i) {
            const Word coordinate = bit(i);
            int segment = 0;
            for (int j = 0; j < tree_rows_; ++j) {
                segment |= int(bool(coordinate & rows_[j])) << j;
            }
            // An odd non-unit segment toggles each unit syndrome indicated
            // by its binary label (Eq. 10). The high bit enforces Eq. 9
            // for all segments, including segment zero, when available.
            effect_[i] = segment | (even_ ? segment_count : 0);
        }
    }

    int segment(int coordinate) const {
        return effect_[coordinate] & ((1 << tree_rows_) - 1);
    }

    int constraints() const {
        return tree_rows_ + even_;
    }

    Answer decode(const Code& code, const Frame& frame, int64_t deadline) const {
        const Word hard = frame.hard & live_;
        const Word forced = frame.hard ^ hard;
        const Syndrome target = forced ? code.syndrome(hard) : frame.target;
        if (!target) return {forced, frame.cost(forced), 0, true, true};
        std::array<int, max_bits> order;
        int length = 0;
        for (int i : frame.order) {
            if (live_ & bit(i)) order[length++] = i;
        }
        // Preserve the channel-reliability basis for timeout fallback.
        const auto fallback_order = order;
        uint64_t work = 1;
        const auto fallback = [&] {
            const Word correction = order_zero(target, code, fallback_order, length) | forced;
            return Answer{correction, frame.cost(correction), work};
        };
        if (cpu_ns() >= deadline) return fallback();

        const int midpoint_rank = (length - 1) / 2;
        const Cost smallest = frame.weight[order[0]];
        const Cost delta = frame.weight[order[midpoint_rank]] - smallest;
        const Cost intercept = delta > 0
            ? std::max(Cost{0}, (smallest * midpoint_rank + delta / 2) / delta - 1) : 0;
        const int segment_count = 1 << tree_rows_;
        const int states = even_ ? 2 * segment_count : segment_count;
        int projected = even_ ? segment_count * parity(hard) : 0;
        for (int j = 0; j < tree_rows_; ++j) projected |= parity(hard & rows_[j]) << j;
        std::array<Cost, max_bits> weights;
        if constexpr (local_ranks) {
            std::array<int, 1 << max_tree_rows> ranks{};
            for (int i = 0; i < length; ++i) weights[order[i]] = ++ranks[segment(order[i])];
            std::stable_sort(order.begin(), order.begin() + length,
                             [&](int a, int b) { return weights[a] < weights[b]; });
        } else {
            for (int i = 0; i < length; ++i) weights[order[i]] = intercept + i + 1;
        }
        // This is the least remaining rank cost for each XOR of segment
        // effects. An effect encodes the deficit of the unit parities and,
        // for even codes, the total deficit that determines segment zero.
        std::array<std::array<Cost, max_states>, max_bits + 1> lower;
        lower[length].fill(infinity);
        lower[length][0] = 0;
        for (int i = length; i-- > 0;) {
            const int effect = effect_[order[i]];
            const Cost weight = weights[order[i]];
            for (int s = 0; s < states; ++s) {
                lower[i][s] = std::min(lower[i + 1][s], weight + lower[i + 1][s ^ effect]);
            }
        }
        uint64_t visited = 0;
        bool timed_out = false;
        Word hit = 0;
        Cost bound = lower[0][projected];
        Cost next_bound;
        auto visit = [&](auto&& recurse, int i, Cost weight, int remaining,
                         Syndrome syndrome, Word correction) -> bool {
            if ((++visited & 63) == 0 && cpu_ns() >= deadline) {
                timed_out = true;
                return true;
            }
            const Cost estimate = weight + lower[i][remaining];
            if (estimate > bound) {
                next_bound = std::min(next_bound, estimate);
                return false;
            }
            // A correction is emitted once, on reaching the exact bucket
            // for its cost. Its segment parities already satisfy Eq. 8/9.
            if (weight == bound) {
                ++work;
                if (syndrome == target) {
                    hit = correction;
                    return true;
                }
                // Failed candidates can still extend into the next rank bucket.
            }
            for (; i < length; ++i) {
                const int coordinate = order[i];
                const Cost added = weight + weights[coordinate];
                if (added > bound) {
                    next_bound = std::min(next_bound, added);
                    break;
                }
                if (recurse(recurse, i + 1, added, remaining ^ effect_[coordinate],
                            syndrome ^ code.column[coordinate], correction | bit(coordinate))) return true;
            }
            return false;
        };
        while (bound < infinity && cpu_ns() < deadline) {
            next_bound = infinity;
            if (visit(visit, 0, 0, projected, 0, 0)) {
                if (timed_out) break;
                const Word correction = hit | forced;
                return {correction, frame.cost(correction), work};
            }
            bound = next_bound;
        }
        return fallback();
    }
};
