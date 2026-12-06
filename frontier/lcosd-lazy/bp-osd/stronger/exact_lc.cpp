#define UCUP_FRONTIER
#include "compare.cpp"
#include "lcosd.hpp"
#include <random>

int main() {
    std::mt19937 prng(744365);
    // Positive integer weights contribute zero to the soft stopping margin
    // at this scale. Zero weights contribute zero for every finite scale.
    constexpr double no_dai_margin_scale = 1000;
    for (int panel = 0; panel < 4; ++panel) {
        const int n = 16, k = 10;
        const bool shortened = panel >= 2;
        std::vector<Word> matrix;
        for (int row = 0; row < n - k; ++row) {
            matrix.push_back(bit(k + row) | (prng() & ((1u << k) - 1)));
        }
        if (shortened) matrix.back() = bit(n - 1);
        const Code code(n, matrix);
        std::vector<int> llr(n);
        for (int trial = 0; trial < 96; ++trial) {
            for (auto& v : llr) v = int(prng() % 37) - 18;
            if (shortened) llr.back() = 0;
            const Frame frame(code, llr);
            const Basis basis(code, frame);
            Cost truth = 1u << 29;
            for (Word x = 0; x <= code.all; ++x) {
                if (code.syndrome(x) == frame.target) truth = std::min(truth, frame.cost(x));
            }
            const auto one = lc_osd<2>(frame, basis, n, no_dai_margin_scale, cpu_ns() + 1000000000);
            const auto two = lc_osd<4>(frame, basis, n, no_dai_margin_scale, cpu_ns() + 1000000000);
            for (const auto& a : {one,two}) {
                if (!a.certified || a.value != truth || a.value != frame.cost(a.correction) ||
                    code.syndrome(a.correction) != frame.target) return 1;
            }
        }
    }
    std::cout << "768 certified trellis outputs equal exhaustive ML optimum\n";
}
