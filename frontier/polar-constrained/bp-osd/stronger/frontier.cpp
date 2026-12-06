#define UCUP_FRONTIER
#include "compare.cpp"
#include "projected.hpp"
#include <tuple>
#include "scl.hpp"

int main(int argc, char** argv) {
    constexpr const char* labels[] = {"projected", "scl2", "scl4", "rescue", "seeded", "crc4", "crc8", "crc16", "projected28", "projected40"};
    constexpr int arms = sizeof(labels) / sizeof(*labels);
    if (argc != 1 + arms + 3) return 1;
    std::array<int64_t, arms> limits;
    for (int arm = 0; arm < arms; ++arm) limits[arm] = std::stoll(argv[arm + 1]);
    const int frozen_rows = std::stoi(argv[arms + 1]);
    const double gate = std::stod(argv[arms + 2]);
    const auto extra = std::stoll(argv[arms + 3]);
    int n, rows, frames;
    int64_t ceiling;
    std::string input;
    double scale;
    if (!(std::cin >> n >> rows >> frames >> ceiling >> input >> scale) ||
        n < 2 || n > max_bits || (n & (n - 1)) || rows < 1 || rows > 64 ||
        frames < 1 || scale <= 0 || frozen_rows < 1 || frozen_rows > rows) return 1;
    const Word information = parse_word(input);
    std::vector<Word> checks;
    Word frozen = 0;
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word row = parse_word(input);
        checks.push_back(row);
        if (i >= frozen_rows) continue;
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
    std::array<Word, max_bits> rules{};
    for (int row = frozen_rows; row < rows; ++row) {
        // Transform the codeword check to a check on the polar input.
        Word input_check = 0;
        for (int k = 0; k < n; ++k) {
            Word generator = 0;
            for (int j = k; ; j = (j - 1) & k) {
                generator |= bit(j);
                if (j == 0) break;
            }
            if (parity(checks[row] & generator)) input_check |= bit(k);
        }
        input_check &= allowed;
        if (!input_check) return 1;
        int last = n - 1;
        while (!(input_check & bit(last))) --last;
        if (rules[last]) return 1;
        rules[last] = input_check ^ bit(last);
        if (!rules[last]) return 1;
    }
    const int64_t charge = (cpu_ns() - setup + frames - 1) / frames;
    std::vector<int> llr(n);
    std::cout << "arm,cpu_ns,valid,frame_error,info_errors,bit_errors,objective,work,certified,osd2_complete,list_complete\n";
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word sent = parse_word(input);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (int j = 0; j < arms; ++j) {
            const int arm = (i + j) % arms;
            const int64_t start = cpu_ns();
            const int64_t deadline = start + limits[arm] - charge;
            Answer answer{0, 0, 0, true, true};
            Word hard = 0;
            bool base_list_complete = arm >= 1 && arm <= 7;
            if (arm == 0 || arm >= 8) {
                const Frame frame(code, llr);
                hard = frame.hard;
                if (frame.target) {
                    answer = bounded_osd(frame, Basis(code, frame), n,
                                         std::min(deadline, start + 255000),
                                         true, scale, 32, true, projected_triples);
                }
            } else {
                for (int k = 0; k < n; ++k) {
                    if (llr[k] < 0) hard |= bit(k);
                }
                if (code.syndrome(hard)) {
                    switch (arm) {
                        case 1: case 3: case 4:
                            answer = PolarList<2>(llr, allowed, deadline).decode(code, hard, frozen_rows);
                            base_list_complete = answer.osd2_complete;
                            if (arm >= 3 && (answer.value * scale >= gate || !answer.certified) &&
                                cpu_ns() < deadline) {
                                const int64_t rescue_end = std::min<int64_t>(deadline, cpu_ns() + extra);
                                const Frame frame(code, llr);
                                const Answer alternative = bounded_osd(
                                    frame, Basis(code, frame), n, rescue_end, true, scale, 32, true,
                                    projected_triples, arm == 4 ? &answer : nullptr);
                                if (arm == 4 && alternative.value > answer.value) {
                                    std::cerr << "seeded OSD discarded its incumbent\n";
                                    return 1;
                                }
                                if (alternative.value < answer.value) answer = alternative;
                            }
                            break;
                        case 2:
                            answer = PolarList<4>(llr, allowed, deadline).decode(code, hard, frozen_rows);
                            break;
                        case 5:
                            answer = PolarList<4, true>(llr, allowed, deadline, rules.data())
                                         .decode(code, hard, frozen_rows);
                            break;
                        case 6:
                            answer = PolarList<8, true>(llr, allowed, deadline, rules.data())
                                         .decode(code, hard, frozen_rows);
                            break;
                        case 7:
                            answer = PolarList<16, true>(llr, allowed, deadline, rules.data())
                                         .decode(code, hard, frozen_rows);
                            break;
                    }
                    if (arm == 2 || arm >= 5) base_list_complete = answer.osd2_complete;
                }
            }
            const Word decoded = hard ^ answer.correction;
            const bool valid = !code.syndrome(decoded);
            const auto used = cpu_ns() - start + charge;
            const Word errors = decoded ^ sent;
            std::cout << labels[arm] << ',' << used << ',' << valid << ',' << !!errors << ','
                      << count(errors & information) << ',' << count(errors) << ',' << answer.value << ','
                      << answer.work << ',' << answer.certified << ',' << answer.osd2_complete << ','
                      << base_list_complete << '\n';
        }
    }
}
