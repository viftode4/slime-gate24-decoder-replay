#define UCUP_FRONTIER
#include "../polar/bp-osd/stronger/compare.cpp"
#include "../polar/bp-osd/stronger/projected.hpp"
#include <tuple>
#include "scl.hpp"

constexpr int64_t outer_ns = 500000;
constexpr int64_t list_ns = 440000;
constexpr int64_t projected_ns = 255000;
constexpr int64_t rescue_ns = 60000;
constexpr int rescue_gate = 24;

Word transform(Word u, int n) {
    for (int stride = 1; stride < n; stride *= 2) {
        for (int i = 0; i < n; ++i) {
            if (!(i & stride) && (u & bit(i + stride))) u ^= bit(i);
        }
    }
    return u;
}

void projected_search(const Frame& frame, const Basis& basis, Word center,
                      const CostTable& scorer, const QuantizedBound& bound,
                      int64_t deadline, Answer& best, double) {
    projected_triples(frame, basis, center, scorer, bound, deadline, best);
}

int main() {
    enum Arm {fast4, fast8, fallback4, fallback8, dynamic4, dynamic8, projected, rescue, arms};
    constexpr const char* labels[arms] = {
        "fast4", "fast8", "fallback4", "fallback8", "dynamic4", "dynamic8", "projected", "rescue"
    };
    int n, rows, frames, frozen_rows;
    int64_t ceiling;
    double scale;
    std::string hex;
    if (!(std::cin >> n >> rows >> frozen_rows >> frames >> ceiling >> hex >> scale) ||
        n < 2 || n > max_bits || (n & (n - 1)) || rows > 64 || frozen_rows < 1 ||
        frozen_rows >= rows || ceiling != outer_ns || frames < 1 || scale <= 0) return 1;
    const Word payload = parse_word(hex);
    std::vector<Word> checks;
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> hex)) return 1;
        checks.push_back(parse_word(hex));
    }

    const auto setup = cpu_ns();
    const Code code(n, checks);
    Word frozen = 0;
    for (int i = 0; i < frozen_rows; ++i) {
        const int position = first(checks[i]);
        if (frozen & bit(position)) return 1;
        Word expected = 0;
        for (int j = 0; j < n; ++j) {
            if ((j & position) == position) expected |= bit(j);
        }
        if (checks[i] != expected) return 1;
        frozen |= bit(position);
    }
    const Word allowed = code.all ^ frozen;
    std::array<Word, max_bits> rules{};
    for (int i = frozen_rows; i < rows; ++i) {
        Word input_check = 0;
        for (int k = 0; k < n; ++k) {
            if (parity(checks[i] & transform(bit(k), n))) input_check |= bit(k);
        }
        input_check &= allowed;
        if (!input_check) return 1;
        int last = n - 1;
        while (!(input_check & bit(last))) --last;
        if (rules[last] || (payload & bit(last))) return 1;
        rules[last] = input_check ^ bit(last);
        if (!rules[last]) return 1;
    }
    if (!payload || (payload & ~allowed)) return 1;
    const auto charge = (cpu_ns() - setup + frames - 1) / frames;
    const auto leaf_setup = cpu_ns();
    const SmallPolarNodes leaves(n, allowed);
    const auto leaf_charge = (cpu_ns() - leaf_setup + frames - 1) / frames;

    std::vector<int> llr(n);
    std::cout << "arm,cpu_ns,valid,frame_error,payload_errors,codeword_errors,objective,"
                 "erasure,list_incomplete,base_erasure,escalated,improved\n";
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> hex)) return 1;
        const Word sent = parse_word(hex);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (int j = 0; j < arms; ++j) {
            const int arm = (i + j) % arms;
            const auto start = cpu_ns();
            const auto setup_charge = charge + (arm <= fallback8 ? leaf_charge : 0);
            const auto deadline = start + list_ns - setup_charge;
            Word hard = 0;
            for (int k = 0; k < n; ++k) if (llr[k] < 0) hard |= bit(k);
            Answer answer{0, 0, 0, true, true};
            bool base_erasure = false;
            bool incomplete = false;
            bool erased = false;
            bool escalated = false;
            bool improved = false;
            if (code.syndrome(hard)) {
                if (arm <= fallback8) {
                    const bool allow_fallback = arm == fallback4 || arm == fallback8;
                    answer = (arm == fast4 || arm == fallback4)
                        ? PolarList<4, false, 2>(llr, allowed, deadline, nullptr, &leaves)
                          .decode(code, hard, frozen_rows, !allow_fallback)
                        : PolarList<8, false, 2>(llr, allowed, deadline, nullptr, &leaves)
                          .decode(code, hard, frozen_rows, !allow_fallback);
                    base_erasure = !answer.certified;
                    incomplete = !answer.osd2_complete;
                    erased = base_erasure && !allow_fallback;
                } else if (arm == dynamic4) {
                    answer = PolarList<4, true>(llr, allowed, deadline, rules.data())
                        .decode(code, hard, frozen_rows);
                    base_erasure = !answer.certified;
                    incomplete = !answer.osd2_complete;
                } else if (arm == dynamic8) {
                    answer = PolarList<8, true>(llr, allowed, deadline, rules.data())
                        .decode(code, hard, frozen_rows);
                    base_erasure = !answer.certified;
                    incomplete = !answer.osd2_complete;
                } else if (arm == projected) {
                    const Frame frame(code, llr);
                    answer = bounded_osd(frame, Basis(code, frame), n, start + projected_ns - setup_charge,
                                         true, scale, 32, true, projected_search);
                } else {
                    answer = PolarList<2, true>(llr, allowed, deadline, rules.data())
                        .decode(code, hard, frozen_rows);
                    base_erasure = !answer.certified;
                    incomplete = !answer.osd2_complete;
                    if ((answer.value * scale >= rescue_gate || base_erasure) && cpu_ns() < deadline) {
                        escalated = true;
                        const auto end = std::min(deadline, cpu_ns() + rescue_ns);
                        const Frame frame(code, llr);
                        const Answer alternative = bounded_osd(frame, Basis(code, frame), n, end,
                                                              true, scale, 32, true, projected_search,
                                                              &answer);
                        if (alternative.value > answer.value) return 1;
                        improved = alternative.value < answer.value;
                        answer = alternative;
                    }
                }
            }
            const auto elapsed = cpu_ns() - start + setup_charge;
            const Word decoded = hard ^ answer.correction;
            const bool valid = !erased && !code.syndrome(decoded);
            if (!erased && !valid) return 1;
            const Word errors = decoded ^ sent;
            const int payload_errors = erased ? 0 : count(transform(errors, n) & payload);
            std::cout << labels[arm] << ',' << elapsed << ',' << valid << ',' << (erased || !!errors)
                      << ',' << payload_errors << ',' << (erased ? 0 : count(errors))
                      << ',' << (erased ? -1 : answer.value)
                      << ',' << erased << ',' << incomplete << ',' << base_erasure
                      << ',' << escalated << ',' << improved << '\n';
        }
    }
}
