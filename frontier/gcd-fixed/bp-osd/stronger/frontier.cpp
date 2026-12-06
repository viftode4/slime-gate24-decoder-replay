#define UCUP_FRONTIER
#include "compare.cpp"
#include "projected.hpp"

Answer scored_gcd(const Frame& frame, const Basis& basis, int n, int64_t deadline, bool fixed) {
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    if (!best.value || basis.moves.empty()) return best;
    std::array<unsigned, max_bits> ordered{};
    const unsigned size = basis.free_bits.size();
    std::iota(ordered.begin(), ordered.begin() + size, 0);
    if (fixed) {
        std::sort(ordered.begin(), ordered.begin() + size, [&](unsigned a, unsigned b) {
            const Cost first = frame.weight[basis.free_bits[a]], second = frame.weight[basis.free_bits[b]];
            return first != second ? first < second : a < b;
        });
    }
    const auto weight = [&](unsigned rank) { return frame.weight[basis.free_bits[ordered[rank]]]; };
    const auto move = [&](unsigned rank) { return basis.moves[ordered[rank]]; };
    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    std::priority_queue<Guess, std::vector<Guess>, std::greater<Guess>> queue;
    queue.push({weight(0), 0, center ^ move(0)});
    while (!queue.empty() && queue.top().partial < best.value) {
        if ((best.work % 32 == 0) && cpu_ns() >= deadline) return best;
        const Guess current = queue.top();
        queue.pop();
        ++best.work;
        if (lower(current.correction) < best.value) {
            best.consider(current.correction, cost.dense(current.correction));
        }
        const size_t next = current.last + 1;
        if (next == size) continue;
        const Cost extra = weight(next);
        const Word extended = current.correction ^ move(next);
        const Cost shifted = current.partial + extra - weight(current.last);
        if (shifted < best.value) {
            queue.push({shifted, next, extended ^ move(current.last)});
        }
        if (current.partial + extra < best.value) {
            queue.push({current.partial + extra, next, extended});
        }
    }
    best.certified = true;
    return best;
}

int main(int argc, char** argv) {
    constexpr const char* labels[] = {"projected", "fixed", "adaptive"};
    constexpr int arms = sizeof(labels) / sizeof(*labels);
    if (argc != arms + 1) return 1;
    std::array<int64_t, arms> limits;
    for (int i = 0; i < arms; ++i) limits[i] = std::stoll(argv[i + 1]);
    int n, rows, frames;
    int64_t ceiling;
    std::string input;
    double scale;
    if (!(std::cin >> n >> rows >> frames >> ceiling >> input >> scale) ||
        n < 2 || n > max_bits || rows < 1 || rows > 64 || frames < 1 || scale <= 0) return 1;
    const Word information = parse_word(input);
    std::vector<Word> checks;
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> input)) return 1;
        checks.push_back(parse_word(input));
    }
    const auto setup = cpu_ns();
    const Code code(n, checks);
    const auto shared_charge = (cpu_ns() - setup + frames - 1) / frames;
    std::vector<int> llr(n);
    const auto fixed_setup = cpu_ns();
    const Basis fixed(code, Frame(code, llr));
    const auto fixed_charge = (cpu_ns() - fixed_setup + frames - 1) / frames;
    std::cout << "arm,cpu_ns,valid,frame_error,info_errors,bit_errors,objective,work,certified,osd2_complete\n";
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word sent = parse_word(input);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (int j = 0; j < arms; ++j) {
            const int arm = (i + j) % arms;
            const auto charge = shared_charge + (arm == 1 ? fixed_charge : 0);
            const auto start = cpu_ns();
            const auto deadline = start + limits[arm] - charge;
            const Frame frame(code, llr, arm != 1);
            Answer answer{0, 0, 0, true, true};
            if (frame.target) {
                if (arm == 0) {
                    answer = bounded_osd(frame, Basis(code, frame), n, deadline, true,
                                         scale, 32, true, projected_triples);
                } else if (arm == 1) {
                    answer = scored_gcd(frame, fixed, n, deadline, true);
                } else {
                    answer = scored_gcd(frame, Basis(code, frame), n, deadline, false);
                }
            }
            const auto used = cpu_ns() - start + charge;
            const Word decoded = frame.hard ^ answer.correction;
            const Word errors = decoded ^ sent;
            std::cout << labels[arm] << ',' << used << ',' << !code.syndrome(decoded) << ','
                      << !!errors << ',' << count(errors & information) << ',' << count(errors) << ','
                      << answer.value << ',' << answer.work << ',' << answer.certified << ','
                      << answer.osd2_complete << '\n';
        }
    }
}
