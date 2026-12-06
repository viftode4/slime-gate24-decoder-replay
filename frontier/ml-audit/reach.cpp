#define UCUP_FRONTIER
#include "../gcd-fixed/bp-osd/stronger/compare.cpp"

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
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word truth = parse_word(input);
        for (int& llr : llrs) if (!(std::cin >> llr)) return 1;
        const Frame frame(code, llrs);
        const Basis basis(code, frame);
        const Word correction = truth ^ frame.hard;
        int order = 0;
        int rank_sum = 0;
        Word free_mask = 0;
        for (size_t rank = 0; rank < basis.free_bits.size(); ++rank) {
            const Word coordinate = bit(basis.free_bits[rank]);
            free_mask |= coordinate;
            if (!(correction & coordinate)) continue;
            ++order;
            rank_sum += rank;
        }
        Word reconstructed = basis.solve(frame.target);
        for (size_t rank = 0; rank < basis.free_bits.size(); ++rank) {
            if (correction & bit(basis.free_bits[rank])) reconstructed ^= basis.moves[rank];
        }
        if (reconstructed != correction || code.syndrome(truth)) return 2;
        int residual = 0;
        int pivots = 0;
        for (auto position = frame.order.rbegin(); position != frame.order.rend(); ++position) {
            if (free_mask & bit(*position)) continue;
            residual += bool(correction & bit(*position));
            if (++pivots == 10) break;
        }
        std::cout << order << ',' << rank_sum << ',' << residual << ',' << frame.cost(correction) << '\n';
    }
}
