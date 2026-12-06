#define UCUP_FRONTIER
#include "../gcd-fixed/bp-osd/stronger/compare.cpp"
#include "../gcd-fixed/bp-osd/stronger/projected.hpp"

namespace {

constexpr uint64_t lower_work_limit = 131072;
constexpr uint64_t upper_work_limit = 524288;
constexpr int64_t projected_budget = 255000;

struct Audit {
    Answer best;
    bool certified_lower = false;
    Cost unseen_bound;
};

Audit exact_search(const Frame& frame, const Basis& basis, int n, const Answer& incumbent) {
    const Word center = basis.solve(frame.target);
    Answer best = incumbent;
    best.work = 0;
    best.certified = false;
    best.consider(center, frame.cost(center));
    if (!best.value || basis.moves.empty()) {
        best.certified = true;
        return {best, true, best.value};
    }

    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    std::priority_queue<Guess, std::vector<Guess>, std::greater<Guess>> queue;
    queue.push({frame.weight[basis.free_bits[0]], 0, center ^ basis.moves[0]});
    for (const uint64_t limit : {lower_work_limit, upper_work_limit}) {
        while (!queue.empty() && queue.top().partial < best.value && best.work < limit) {
            const Guess current = queue.top();
            queue.pop();
            ++best.work;
            if (lower(current.correction) < best.value) {
                best.consider(current.correction, cost.dense(current.correction));
            }
            const size_t next = current.last + 1;
            if (next == basis.moves.size()) continue;
            const Cost weight = frame.weight[basis.free_bits[next]];
            const Word extended = current.correction ^ basis.moves[next];
            const Cost shifted = current.partial + weight - frame.weight[basis.free_bits[current.last]];
            if (shifted < best.value) queue.push({shifted, next, extended ^ basis.moves[current.last]});
            if (current.partial + weight < best.value) queue.push({current.partial + weight, next, extended});
        }
        if (queue.empty() || queue.top().partial >= best.value) {
            best.certified = true;
            return {best, limit == lower_work_limit, best.value};
        }
    }
    return {best, false, queue.top().partial};
}

}  // namespace

int main() {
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
    std::cout << "projected_cpu_ns,gcd_search_cpu_ns,projected_fe,gcd_fe,projected_info_errors,"
                 "gcd_info_errors,projected_bit_errors,gcd_bit_errors,projected_objective,gcd_objective,"
                 "truth_objective,unseen_bound,projected_work,gcd_work,certified_lower,certified,osd2_complete,valid\n";
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word sent = parse_word(input);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;

        const auto started = cpu_ns();
        const Frame frame(code, llr);
        const Basis basis(code, frame);
        const Answer projected = frame.target
            ? bounded_osd(frame, basis, n, started + projected_budget - shared_charge, true,
                          scale, 32, true, projected_triples)
            : Answer{0, 0, 0, true, true};
        const auto started_gcd = cpu_ns();
        const auto audit = exact_search(frame, basis, n, projected);
        const auto finished = cpu_ns();

        const Answer &gcd_result = audit.best;
        const Word projected_codeword = projected.correction ^ frame.hard;
        const Word gcd_codeword = gcd_result.correction ^ frame.hard;
        const Word projected_error = projected_codeword ^ sent;
        const Word gcd_error = gcd_codeword ^ sent;
        const Cost truth_objective = frame.cost(sent ^ frame.hard);
        const bool valid = !code.syndrome(gcd_codeword) && !code.syndrome(projected_codeword)
            && projected.value == frame.cost(projected.correction)
            && gcd_result.value == frame.cost(gcd_result.correction)
            && (!gcd_result.certified || gcd_result.value <= truth_objective);
        if (!valid) return 2;
        std::cout << started_gcd - started + shared_charge << ',' << finished - started_gcd << ','
                  << !!projected_error << ',' << !!gcd_error << ',' << count(projected_error & information)
                  << ',' << count(gcd_error & information) << ',' << count(projected_error)
                  << ',' << count(gcd_error) << ',' << projected.value << ',' << gcd_result.value
                  << ',' << truth_objective << ',' << audit.unseen_bound << ',' << projected.work
                  << ',' << gcd_result.work << ',' << audit.certified_lower << ',' << gcd_result.certified
                  << ',' << projected.osd2_complete << ',' << valid << '\n';
    }
}
