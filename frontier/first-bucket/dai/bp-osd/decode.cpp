// Word, frame, basis, and GCD comparator adapted from the frozen reach.cpp.
#include <algorithm>
#include <array>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <numeric>
#include <queue>
#include <stdexcept>
#include <string>
#include <vector>

using Word = __uint128_t;
using Syndrome = uint64_t;
using Cost = int64_t;
constexpr int max_bits = 128;

Word bit(int i) { return Word{1} << i; }
int first(Word x) {
    uint64_t low = x;
    return low ? __builtin_ctzll(low) : 64 + __builtin_ctzll(x >> 64);
}
int count(Word x) { return __builtin_popcountll(x) + __builtin_popcountll(x >> 64); }
int parity(Word x) { return count(x) & 1; }

int64_t cpu_ns() {
    timespec stamp{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &stamp)) throw std::runtime_error("process clock");
    return stamp.tv_sec * 1000000000LL + stamp.tv_nsec;
}

Word parse_word(const std::string& hex) {
    Word x = 0;
    if (hex.empty() || hex.size() > 32) throw std::runtime_error("hex word length");
    for (char c : hex) {
        if (c >= '0' && c <= '9') x = (x << 4) | (c - '0');
        else if (c >= 'a' && c <= 'f') x = (x << 4) | (c - 'a' + 10);
        else throw std::runtime_error("hex digit");
    }
    return x;
}

struct Code {
    int n;
    Word all;
    std::vector<Word> checks;
    std::array<Syndrome, max_bits> column{};

    Code(int n_, const std::vector<Word>& rows) : n(n_), all(~Word{0} >> (128 - n_)), checks(rows) {
        for (size_t j = 0; j < checks.size(); ++j) {
            if (!checks[j] || (checks[j] & ~all)) throw std::runtime_error("invalid parity row");
            for (Word x = checks[j]; x; x &= x - 1) column[first(x)] |= Syndrome{1} << j;
        }
    }

    Syndrome syndrome(Word x) const {
        Syndrome out = 0;
        for (; x; x &= x - 1) out ^= column[first(x)];
        return out;
    }
};

struct Frame {
    std::array<Cost, max_bits> weight{};
    std::vector<int> order;
    Word hard = 0;
    Syndrome target;

    Frame(const Code& code, const std::vector<int>& llr, bool sort = true) : order(sort ? code.n : 0) {
        for (int i = 0; i < code.n; ++i) {
            if (llr[i] < 0) hard |= bit(i);
            weight[i] = std::abs(Cost{llr[i]});
        }
        target = code.syndrome(hard);
        if (!sort) return;
        std::iota(order.begin(), order.end(), 0);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return weight[a] < weight[b]; });
    }

    Cost cost(Word x) const {
        Cost out = 0;
        for (; x; x &= x - 1) out += weight[first(x)];
        return out;
    }
};

struct Basis {
    std::array<Syndrome, 64> image{};
    std::array<Word, 64> preimage{};
    std::vector<int> free_bits;
    std::vector<Word> moves;

    Basis(const Code& code, const Frame& frame) {
        for (int i : frame.order) {
            Syndrome s = code.column[i];
            Word x = bit(i);
            while (s) {
                int p = 63 - __builtin_clzll(s);
                if (!image[p]) {
                    image[p] = s;
                    preimage[p] = x;
                    break;
                }
                s ^= image[p];
                x ^= preimage[p];
            }
            if (!s) {
                free_bits.push_back(i);
                moves.push_back(x);
            }
        }
    }

    Word solve(Syndrome s) const {
        Word x = 0;
        while (s) {
            int p = 63 - __builtin_clzll(s);
            if (!image[p]) throw std::runtime_error("inconsistent syndrome");
            s ^= image[p];
            x ^= preimage[p];
        }
        return x;
    }
};

struct Answer {
    Word correction;
    Cost value;
    uint64_t work = 0;
    bool certified = false;
    bool osd2_complete = false;

    void consider(Word x, Cost v) {
        if (v < value) {
            value = v;
            correction = x;
        }
    }
};

struct Guess {
    Cost partial;
    size_t last;
    Word correction;
    bool operator>(const Guess& other) const { return partial > other.partial; }
};

// Enumerate free-coordinate flips by increasing partial weight. Appending
// the next bit and replacing the last bit generate each nonempty subset once.
Answer gcd(const Frame& frame, const Basis& basis, int64_t deadline,
           const Answer* incumbent = nullptr) {
    Word center = basis.solve(frame.target);
    Answer answer{center, frame.cost(center)};
    if (incumbent) answer.consider(incumbent->correction, incumbent->value);
    std::priority_queue<Guess, std::vector<Guess>, std::greater<Guess>> queue;
    if (!basis.free_bits.empty()) {
        queue.push({frame.weight[basis.free_bits[0]], 0, center ^ basis.moves[0]});
    }
    while (!queue.empty() && queue.top().partial < answer.value) {
        if (cpu_ns() >= deadline) return answer;
        Guess current = queue.top();
        queue.pop();
        ++answer.work;
        answer.consider(current.correction, frame.cost(current.correction));
        size_t next = current.last + 1;
        if (next == basis.free_bits.size()) continue;
        Cost added = current.partial + frame.weight[basis.free_bits[next]];
        Word extended = current.correction ^ basis.moves[next];
        Cost shifted = added - frame.weight[basis.free_bits[current.last]];
        if (shifted < answer.value) queue.push({shifted, next, extended ^ basis.moves[current.last]});
        if (added < answer.value) queue.push({added, next, extended});
    }
    answer.certified = true;
    return answer;
}

struct TannerGraph {
    std::vector<std::vector<int>> checks;
    std::vector<int> positions;

    explicit TannerGraph(const Code& code) {
        for (Word row : code.checks) {
            auto& edges = checks.emplace_back();
            for (; row; row &= row - 1) {
                edges.push_back(positions.size());
                positions.push_back(first(row));
            }
        }
    }
};

// Evaluate the entire order-two neighborhood unless the channel objective
// proves that the selected free-coordinate flips already cost too much.
bool osd2(const Frame& channel, const Frame& proposal, const Basis& basis,
          Answer& answer, int64_t deadline) {
    const Word shift = channel.hard ^ proposal.hard;
    const Word center = shift ^ basis.solve(proposal.target);
    answer.consider(center, channel.cost(center));
    const Cost fixed = [&] {
        Cost cost = 0;
        for (int i : basis.free_bits) {
            if (shift & bit(i)) cost += channel.weight[i];
        }
        return cost;
    }();
    for (size_t i = 0; i < basis.moves.size(); ++i) {
        if (cpu_ns() >= deadline) return false;
        const int position = basis.free_bits[i];
        const Cost delta = shift & bit(position) ? -channel.weight[position] : channel.weight[position];
        const Word single = center ^ basis.moves[i];
        if (fixed + delta < answer.value) {
            ++answer.work;
            answer.consider(single, channel.cost(single));
        }
        for (size_t j = i + 1; j < basis.moves.size(); ++j) {
            const int second = basis.free_bits[j];
            const Cost change = shift & bit(second) ? -channel.weight[second] : channel.weight[second];
            if (fixed + delta + change < answer.value) {
                ++answer.work;
                const Word pair = single ^ basis.moves[j];
                answer.consider(pair, channel.cost(pair));
            }
        }
    }
    return true;
}

Answer hybrid(const Code& code, const TannerGraph& graph, const std::vector<int>& llr,
              const Frame& frame, const Basis& channel_basis, int64_t proposal_deadline,
              int64_t deadline) {
    const Word center = channel_basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    std::vector<float> incoming;
    incoming.reserve(graph.positions.size());
    for (int i : graph.positions) incoming.push_back(llr[i]);
    std::vector<float> outgoing(incoming.size());
    std::vector<int> proposal_llr(code.n);
    Word previous_hard = 0;
    std::vector<int> previous_order;
    for (int iteration = 1; iteration <= 24 && best.value && cpu_ns() < proposal_deadline; ++iteration) {
        std::array<float, max_bits> posterior{};
        std::copy(llr.begin(), llr.end(), posterior.begin());
        for (const auto& edges : graph.checks) {
            float smallest = 1e9f;
            float next_smallest = 1e9f;
            int weakest = -1;
            bool negative = false;
            for (int edge : edges) {
                const float message = incoming[edge];
                negative ^= message < 0;
                const float magnitude = message < 0 ? -message : message;
                if (magnitude < smallest) {
                    next_smallest = smallest;
                    smallest = magnitude;
                    weakest = edge;
                } else {
                    next_smallest = std::min(next_smallest, magnitude);
                }
            }
            for (int edge : edges) {
                const float magnitude = 0.8f * (edge == weakest ? next_smallest : smallest);
                const float message = negative != (incoming[edge] < 0) ? -magnitude : magnitude;
                outgoing[edge] = message;
                posterior[graph.positions[edge]] += message;
            }
        }
        for (size_t edge = 0; edge < incoming.size(); ++edge) {
            incoming[edge] = posterior[graph.positions[edge]] - outgoing[edge];
        }
        Word hard = 0;
        for (int i = 0; i < code.n; ++i) {
            if (posterior[i] < 0) hard |= bit(i);
        }
        if (!code.syndrome(hard)) best.consider(frame.hard ^ hard, frame.cost(frame.hard ^ hard));
        if (iteration != 5 && iteration != 12 && iteration != 24) continue;
        for (int i = 0; i < code.n; ++i) {
            proposal_llr[i] = static_cast<int>(std::clamp(posterior[i], -1e9f, 1e9f));
        }
        const Frame proposal(code, proposal_llr);
        if (proposal.hard == previous_hard && proposal.order == previous_order) continue;
        previous_hard = proposal.hard;
        previous_order = proposal.order;
        const Basis basis(code, proposal);
        osd2(frame, proposal, basis, best, proposal_deadline);
    }
    Answer answer = gcd(frame, channel_basis, deadline, &best);
    answer.work += best.work;
    return answer;
}

enum class Arm { hybrid, gcd, osd2 };

void emit(const Code& code, const TannerGraph& graph, const std::vector<int>& llr,
          Word sent, Word information, Arm arm, int64_t budget, int64_t prep_charge) {
    const int64_t start = cpu_ns();
    const Frame frame(code, llr);
    Answer answer{0, 0, 0, true};
    if (frame.target) {
        const Basis basis(code, frame);
        const int64_t deadline = start + budget - prep_charge - 60000;
        if (arm == Arm::hybrid) {
            const int64_t proposal_deadline = start + (deadline - start) * 2 / 3;
            answer = hybrid(code, graph, llr, frame, basis, proposal_deadline, deadline);
        } else if (arm == Arm::gcd) {
            answer = gcd(frame, basis, deadline);
        } else {
            const Word center = basis.solve(frame.target);
            answer = {center, frame.cost(center)};
            answer.osd2_complete = osd2(frame, frame, basis, answer, deadline);
            answer.certified = !answer.value || (answer.osd2_complete && basis.moves.size() <= 2);
        }
    }
    if (arm == Arm::osd2 && !frame.target) answer.osd2_complete = true;
    const Word decoded = frame.hard ^ answer.correction;
    bool valid = true;
    for (Word row : code.checks) valid &= !parity(row & decoded);
    const int64_t elapsed = cpu_ns() - start + prep_charge;
    const Word errors = sent ^ decoded;
    constexpr const char* labels[] = {"hybrid", "gcd", "osd2"};
    std::cout << labels[static_cast<int>(arm)] << ',' << elapsed << ',' << valid << ','
              << !!errors << ',' << count(errors & information) << ',' << count(errors) << ','
              << answer.value << ',' << answer.work << ',' << answer.certified << ','
              << answer.osd2_complete << '\n';
}

int main() {
    int n, rows, frames;
    int64_t budget;
    std::string input;
    if (!(std::cin >> n >> rows >> frames >> budget >> input) || n < 1 || n > max_bits ||
        rows < 1 || rows > 64 || frames < 1 || budget < 65000) return 1;
    const Word information = parse_word(input);
    std::vector<Word> checks;
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> input)) return 1;
        checks.push_back(parse_word(input));
    }
    int64_t start = cpu_ns();
    const Code code(n, checks);
    const int64_t common = cpu_ns() - start;
    start = cpu_ns();
    const TannerGraph graph(code);
    const int64_t extra = cpu_ns() - start;
    const int64_t common_charge = (common + frames - 1) / frames;
    const int64_t hybrid_charge = (common + extra + frames - 1) / frames;
    std::cout << "arm,cpu_ns,valid,frame_error,info_errors,bit_errors,objective,work,certified,osd2_complete\n";
    std::vector<int> llr(n);
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word sent = parse_word(input);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (int j = 0; j < 3; ++j) {
            const auto arm = static_cast<Arm>((i + j) % 3);
            emit(code, graph, llr, sent, information, arm, budget,
                 arm == Arm::hybrid ? hybrid_charge : common_charge);
        }
    }
}
