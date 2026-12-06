#define UCUP_FRONTIER
#include "compare.cpp"
#include "projected.hpp"
#include "zero.hpp"

void original(const Frame& frame, const Basis& basis, Word center,
              const CostTable& cost, const QuantizedBound& lower,
              int64_t deadline, Answer& best, double) {
    projected_triples(frame, basis, center, cost, lower, deadline, best);
}

void zero_only(const Frame& frame, const Basis& basis, Word center,
               const CostTable& cost, const QuantizedBound& lower,
               int64_t deadline, Answer& best, double) {
    zero_residual(frame, basis, center, cost, lower, deadline, best);
}

void extended_zero(const Frame& frame, const Basis& basis, Word center,
                   const CostTable& cost, const QuantizedBound& lower,
                   int64_t deadline, Answer& best, double scale) {
    if (best.value * scale > 32) {
        projected_triples(frame, basis, center, cost, lower, deadline, best);
    } else {
        zero_residual(frame, basis, center, cost, lower, deadline, best);
    }
}

int main(int argc, char** argv) {
    constexpr const char* labels[] = {"projected", "zero", "extended_zero"};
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
    std::cout << "arm,cpu_ns,valid,frame_error,info_errors,bit_errors,objective,work,certified,osd2_complete\n";
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word sent = parse_word(input);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (int j = 0; j < arms; ++j) {
            const int arm = (i + j) % arms;
            const auto charge = shared_charge;
            const auto start = cpu_ns();
            const auto deadline = start + 255000 - charge;
            const Frame frame(code, llr);
            Answer answer{0, 0, 0, true, true};
            if (frame.target) {
                if (arm == 0) {
                    answer = bounded_osd(frame, Basis(code, frame), n, deadline, true,
                                         scale, 32, true, original);
                } else {
                    answer = bounded_osd(frame, Basis(code, frame), n, deadline, true,
                                         scale, limits[arm], true, arm == 1 ? zero_only : extended_zero);
                }
            }
            const auto used = cpu_ns() - start + charge;
            const Word decoded = frame.hard ^ answer.correction;
            if (answer.value != frame.cost(answer.correction)) return 2;
            const Word errors = decoded ^ sent;
            std::cout << labels[arm] << ',' << used << ',' << !code.syndrome(decoded) << ','
                      << !!errors << ',' << count(errors & information) << ',' << count(errors) << ','
                      << answer.value << ',' << answer.work << ',' << answer.certified << ','
                      << answer.osd2_complete << '\n';
        }
    }
}
