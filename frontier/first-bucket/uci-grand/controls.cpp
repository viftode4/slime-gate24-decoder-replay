#define UCUP_FRONTIER
#include "../polar/bp-osd/stronger/compare.cpp"
#include "grand.hpp"
#include <cassert>
#include <random>

int main() {
    constexpr int n = 12;
    std::mt19937 random(35139);
    int tested = 0;
    for (Word fixed : {Word{0}, bit(10) | bit(11)}) {
        std::vector<Word> checks{0x151, 0x226, 0x39c, 0x169};
        for (Word x = fixed; x; x &= x - 1) checks.push_back(bit(first(x)));
        const Code code(n, checks);
        std::vector<int> llr(n);
        const Basis canonical(code, Frame(code, llr));
        const bool even = std::none_of(canonical.moves.begin(), canonical.moves.end(),
                                      [](Word move) { return parity(move); });
        std::vector<Word> words;
        for (Word word = 0; word <= code.all; ++word) {
            if (!code.syndrome(word)) words.push_back(word);
        }
        for (int i = 0; i < 256; ++i) {
            for (int j = 0; j < n; ++j) llr[j] = (fixed & bit(j)) ? 100000 : int(random() % 231) - 115;
            const Frame frame(code, llr);
            if (!frame.target) continue;
            std::vector<int> order;
            std::copy_if(frame.order.begin(), frame.order.end(), std::back_inserter(order),
                         [fixed](int j) { return !(fixed & bit(j)); });
            const int midpoint = (order.size() - 1) / 2;
            const double a = frame.weight[order.front()];
            const double b = frame.weight[order[midpoint]];
            const auto intercept = b > a ? std::max(0L, std::lround(a * midpoint / (b - a) - 1)) : 0L;
            const auto rank_cost = [&](Word correction) {
                long sum = 0;
                for (size_t j = 0; j < order.size(); ++j) {
                    if (correction & bit(order[j])) sum += 1 + j + intercept;
                }
                return sum;
            };
            Cost exact = std::numeric_limits<Cost>::max();
            long rank_exact = std::numeric_limits<long>::max();
            for (Word word : words) {
                exact = std::min(exact, frame.cost(word ^ frame.hard));
                rank_exact = std::min(rank_exact, rank_cost(word ^ frame.hard));
            }
            for (Word x = fixed; x; x &= x - 1) llr[first(x)] = 0;
            const Frame search(code, llr);
            const Basis basis(code, search);
            const auto deadline = cpu_ns() + 100000000;
            const auto exact_gcd = scored_gcd(search, basis, n, deadline, .02, false);
            const auto dai = scored_gcd(search, basis, n, deadline, .02, true);
            const auto orb = orbgrand(code, frame, even, fixed, deadline);
            for (const auto& answer : {exact_gcd, dai, orb}) {
                assert(!code.syndrome(frame.hard ^ answer.correction));
                assert(answer.value == frame.cost(answer.correction));
            }
            assert(exact_gcd.value == exact);
            assert(exact_gcd.certified || exact_gcd.value == 0);
            assert(rank_cost(orb.correction) == rank_exact);
            ++tested;
        }
    }
    std::cout << tested << " paired exhaustive exact-GCD, ORBGRAND rank and DAI validity controls passed\n";
}
