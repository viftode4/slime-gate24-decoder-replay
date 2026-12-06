#define UCUP_FRONTIER
#include "compare.cpp"
#include "projected.hpp"
#include <tuple>
#include "scl.hpp"

struct Gate {
    double minimum_cost;
    double maximum_gap;
    bool unchanged_only;

    bool permits(double cost, double gap, bool changed) const {
        return std::llround(1000 * cost) >= minimum_cost &&
               std::llround(1000 * gap) <= maximum_gap && (!unchanged_only || !changed);
    }
};

int main(int argc, char** argv) {
    constexpr const char* labels[] = {"seeded", "scl4", "selective", "list_only", "fast4", "multibit4", "selective_fast", "gcd4", "shared_gcd4"};
    constexpr int arms = sizeof(labels) / sizeof(*labels);
    if (argc != 7) return 1;
    const Gate selective{std::stod(argv[1]), std::stod(argv[2]), std::stoi(argv[3]) != 0};
    const Gate list_only{std::stod(argv[4]), std::stod(argv[5]), false};
    const bool profile = std::stoi(argv[6]) != 0;
    int n, rows, frames;
    int64_t ceiling;
    std::string input;
    double scale;
    if (!(std::cin >> n >> rows >> frames >> ceiling >> input >> scale) ||
        n < 2 || n > max_bits || (n & (n - 1)) || rows < 1 || rows > 64 ||
        frames < 1 || scale <= 0 || ceiling != 500000) return 1;
    const Word information = parse_word(input);
    std::vector<Word> checks;
    Word frozen = 0;
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word row = parse_word(input);
        checks.push_back(row);
        int index = 0;
        while (index < n && !(row & bit(index))) ++index;
        if (index == n || (frozen & bit(index))) return 1;
        Word expected = 0;
        for (int j = 0; j < n; ++j) {
            if ((j & index) == index) expected |= bit(j);
        }
        if (row != expected) return 1;
        frozen |= bit(index);
    }
    const auto setup = cpu_ns();
    const Code code(n, checks);
    const Word allowed = code.all ^ frozen;
    const int64_t charge = (cpu_ns() - setup + frames - 1) / frames;
    const auto constituent_setup = cpu_ns();
    const SmallPolarNodes leaves(n, allowed);
    const auto constituent_charge = (cpu_ns() - constituent_setup + frames - 1) / frames;
    std::vector<int> llr(n);
    std::cout << "arm,cpu_ns,valid,frame_error,info_errors,bit_errors,objective,work,"
                 "certified,osd2_complete,base_error,base_cost,list_gap,changed,extra_ns,escalated\n";
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word sent = parse_word(input);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (int j = 0; j < arms; ++j) {
            const int arm = (i + j) % arms;
            const auto start = cpu_ns();
            const auto total_charge = charge + ((arm == 5 || arm >= 7) ? constituent_charge : 0);
            const auto deadline = start + 440000 - total_charge;
            Word hard = 0;
            for (int k = 0; k < n; ++k)
                if (llr[k] < 0) hard |= bit(k);
            Answer answer{0, 0, 0, true, true};
            Cost base_cost = 0;
            Cost gap = 0;
            int64_t extra = 0;
            bool base_error = hard != sent;
            bool changed = false;
            bool escalated = false;
            if (code.syndrome(hard)) {
                if (arm == 1) {
                    answer = PolarList<4>(llr, allowed, deadline).decode(code, hard, rows);
                } else if (arm == 4) {
                    answer = PolarList<4, false, 1>(llr, allowed, deadline).decode(code, hard, rows);
                } else if (arm == 5) {
                    answer = PolarList<4, false, 2>(llr, allowed, deadline, nullptr, &leaves)
                                 .decode(code, hard, rows);
                } else if (arm == 7) {
                    answer = PolarList<4, false, 3>(llr, allowed, deadline, nullptr, &leaves)
                                 .decode(code, hard, rows);
                } else if (arm == 8) {
                    answer = PolarList<4, false, 4>(llr, allowed, deadline, nullptr, &leaves)
                                 .decode(code, hard, rows);
                } else {
                    Cost runner_up = std::numeric_limits<Cost>::max();
                    answer = PolarList<2>(llr, allowed, deadline).decode(
                        code, hard, rows, false, arm >= 2 ? &runner_up : nullptr);
                    gap = runner_up == std::numeric_limits<Cost>::max()
                        ? runner_up : runner_up - answer.value;
                    if (arm != 3 && (answer.value * scale >= 24 || !answer.certified) &&
                        cpu_ns() < deadline) {
                        const auto rescue_end = std::min<int64_t>(deadline, cpu_ns() + 60000);
                        const Frame frame(code, llr);
                        const Answer alternative = bounded_osd(
                            frame, Basis(code, frame), n, rescue_end, true, scale,
                            32, true, projected_triples, &answer);
                        if (alternative.value > answer.value) return 1;
                        changed = alternative.value < answer.value;
                        if (changed) answer = alternative;
                    }
                    base_error = (hard ^ answer.correction) != sent;
                    base_cost = answer.value;
                    if (arm >= 2) {
                        const Gate& gate = arm == 3 ? list_only : selective;
                        const double gap_llr = std::min(1e6, gap * scale);
                        if (profile || gate.permits(base_cost * scale, gap_llr, changed)) {
                            const auto begin = cpu_ns();
                            if (begin < deadline) {
                                const Answer additional = arm == 6
                                    ? PolarList<4, false, 1>(llr, allowed, deadline).decode(code, hard, rows)
                                    : PolarList<4>(llr, allowed, deadline).decode(code, hard, rows);
                                if (additional.value < answer.value) answer = additional;
                                escalated = true;
                            }
                            extra = cpu_ns() - begin;
                        }
                    }
                }
            }
            const auto used = cpu_ns() - start + total_charge;
            const Word decoded = hard ^ answer.correction;
            const bool valid = !code.syndrome(decoded);
            const Word errors = decoded ^ sent;
            std::cout << labels[arm] << ',' << used << ',' << valid << ',' << !!errors << ','
                      << count(errors & information) << ',' << count(errors) << ',' << answer.value << ','
                      << answer.work << ',' << answer.certified << ',' << answer.osd2_complete << ','
                      << base_error << ',' << std::llround(1000 * base_cost * scale) << ','
                      << std::llround(1000 * std::min(1e6, gap * scale)) << ','
                      << changed << ',' << extra << ',' << escalated << '\n';
        }
    }
}
