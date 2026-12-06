#define UCUP_FRONTIER
#include "bp-osd/stronger/compare.cpp"
#include "bp-osd/stronger/zero.hpp"

Cost exhaustive_zero(const Frame& frame, const Basis& basis, Word center) {
    Word free_mask = 0;
    for (int coordinate : basis.free_bits) free_mask |= bit(coordinate);
    Word leading_pivots = 0;
    int selected = 0;
    for (auto position = frame.order.rbegin(); position != frame.order.rend(); ++position) {
        const Word coordinate = bit(*position);
        if (coordinate & free_mask) continue;
        leading_pivots |= coordinate;
        if (++selected == 10) break;
    }
    Cost best = frame.cost(center);
    for (size_t first_rank = 0; first_rank + 2 < basis.moves.size(); ++first_rank) {
        for (size_t second = first_rank + 1; second + 1 < basis.moves.size(); ++second) {
            for (size_t third = second + 1; third < basis.moves.size(); ++third) {
                const Word correction = center ^ basis.moves[first_rank] ^ basis.moves[second] ^ basis.moves[third];
                if (!(correction & leading_pivots)) best = std::min(best, frame.cost(correction));
            }
        }
    }
    return best;
}

int main() {
    int length, checks_count, frames;
    int64_t budget;
    std::string input;
    double scale;
    if (!(std::cin >> length >> checks_count >> frames >> budget >> input >> scale)) return 1;
    std::vector<Word> checks;
    for (int i = 0; i < checks_count; ++i) {
        if (!(std::cin >> input)) return 1;
        checks.push_back(parse_word(input));
    }
    const Code code(length, checks);
    std::vector<int> llrs(length);
    int improvements = 0;
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word truth = parse_word(input);
        if (code.syndrome(truth)) return 2;
        for (int& llr : llrs) if (!(std::cin >> llr)) return 1;
        const Frame frame(code, llrs);
        const Basis basis(code, frame);
        const Word center = basis.solve(frame.target);
        Answer result{center, frame.cost(center)};
        zero_residual(frame, basis, center, CostTable(frame, length), QuantizedBound(frame, length),
                      INT64_MAX, result);
        if (result.value != exhaustive_zero(frame, basis, center) ||
            frame.cost(result.correction) != result.value ||
            code.syndrome(frame.hard ^ result.correction)) return 3;
        improvements += result.correction != center;
    }
    std::cout << frames << " exhaustive bucket agreements, " << improvements << " improvements\n";
}
