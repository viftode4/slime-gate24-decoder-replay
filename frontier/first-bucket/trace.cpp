#define UCUP_FRONTIER
#include "../gcd-fixed/bp-osd/stronger/compare.cpp"

static Word witness;
static bool entered, built, encountered, scored;
#include "instrumented.hpp"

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
        witness = truth ^ frame.hard;
        Word free_mask = 0;
        for (int coordinate : basis.free_bits) free_mask |= bit(coordinate);
        if (count(witness & free_mask) != 3) continue;
        int pivots = 0;
        bool zero_residual = true;
        for (auto position = frame.order.rbegin(); position != frame.order.rend(); ++position) {
            if (free_mask & bit(*position)) continue;
            zero_residual &= !(witness & bit(*position));
            if (++pivots == 10) break;
        }
        if (!zero_residual) continue;
        entered = built = encountered = scored = false;
        const Answer traced = bounded_osd(frame, basis, length, cpu_ns() + 255000, true,
                                          scale, 32, true, projected_triples);
        const Cost truth_cost = frame.cost(witness);
        if (scored) std::cout << "witness_scored\n";
        else if (traced.value <= truth_cost) std::cout << "competitive_incumbent\n";
        else if (!entered && !traced.osd2_complete) {
            const bool early = frame.cost(basis.solve(frame.target)) * scale <= 14;
            std::cout << (early ? "order_zero_gate\n" : "osd2_deadline\n");
        } else if (!entered) {
            if (traced.value * scale > 32) return 2;
            std::cout << "extension_gate\n";
        } else if (!built) std::cout << "pair_build_deadline\n";
        else if (!encountered) std::cout << "first_bucket_deadline\n";
        else return 3;
    }
}
