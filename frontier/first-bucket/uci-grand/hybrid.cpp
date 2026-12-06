#define UCUP_FRONTIER
#include "../polar/bp-osd/stronger/compare.cpp"
#include "../polar/bp-osd/stronger/projected.hpp"
#include "../crc-evaluator/scl.hpp"
#include "grand.hpp"
#include "uci_fast_scl_ordered.hpp"
#include <memory>

namespace {
constexpr int64_t outer_ns = 500000;
constexpr int64_t projected_ns = 255000;
constexpr int64_t list_ns = 440000;
constexpr int64_t rescue_ns = 60000;
constexpr int rescue_gate = 24;
enum Arm { aff4, aff8, aff16, aff32, aff_adaptive, projected, rescue, hybrid_arm, gcd_arm, dai_arm, orb_arm, scl4_dai, arms };

void projected_search(const Frame& frame, const Basis& basis, Word center,
                      const CostTable& scorer, const QuantizedBound& bound,
                      int64_t deadline, Answer& best, double) {
    projected_triples(frame, basis, center, scorer, bound, deadline, best);
}
}

int main(int argc, char** argv) {
    if (argc != 6) return 1;
    const Word fixed_zero = parse_word(argv[1]);
    std::array<int64_t, arms> limits{};
    for (int i = gcd_arm; i < arms; ++i) {
        limits[i] = std::stoll(argv[2 + i - gcd_arm]);
        if (limits[i] <= 0 || limits[i] > list_ns) return 1;
    }
    constexpr int list_sizes[] = {4, 8, 16, 32};
    constexpr const char* labels[arms] = {"aff4", "aff8", "aff16", "aff32", "aff_adaptive", "projected", "rescue", "hybrid",
                                         "gcd", "soft_dai", "orbgrand", "scl4_dai"};
    int n, rows, frozen_rows, frames;
    int64_t outer;
    double scale;
    std::string hex;
    if (!(std::cin >> n >> rows >> frozen_rows >> frames >> outer >> hex >> scale) ||
        n != 128 || rows != 64 || frozen_rows != 53 || frames < 1 ||
        outer != outer_ns || scale <= 0) return 1;
    const Word payload = parse_word(hex);
    std::vector<Word> checks;
    std::vector<bool> frozen(n);
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> hex)) return 1;
        checks.push_back(parse_word(hex));
        if (i < frozen_rows) frozen[first(checks.back())] = true;
    }

    const int64_t common_start = cpu_ns();
    const Code code(n, checks);
    const int64_t common_charge = (cpu_ns() - common_start + frames - 1) / frames;
    const auto rescue_setup = cpu_ns();
    Word allowed = 0;
    for (int i = 0; i < n; ++i) if (!frozen[i]) allowed |= bit(i);
    for (Word x = allowed; x; x &= x - 1) {
        if (nr_uci::transform(bit(first(x)), n) & fixed_zero) return 1;
    }
    std::array<Word, max_bits> rules{};
    for (int i = frozen_rows; i < rows; ++i) {
        Word input_check = 0;
        for (int k = 0; k < n; ++k)
            if (parity(checks[i] & nr_uci::transform(bit(k), n))) input_check |= bit(k);
        input_check &= allowed;
        if (!input_check) return 1;
        int last = n - 1;
        while (!(input_check & bit(last))) --last;
        if (rules[last] || (payload & bit(last))) return 1;
        rules[last] = input_check ^ bit(last);
        if (!rules[last]) return 1;
    }
    const auto rescue_charge = (cpu_ns() - rescue_setup + frames - 1) / frames;
    std::array<std::unique_ptr<nr_uci::FastScl>, std::size(list_sizes)> decoders;
    std::array<int64_t, decoders.size()> charges{};
    for (size_t i = 0; i < decoders.size(); ++i) {
        const int64_t setup = cpu_ns();
        decoders[i] = std::make_unique<nr_uci::FastScl>(frozen, list_sizes[i], 11, 0xE21);
        charges[i] = (cpu_ns() - setup + frames - 1) / frames;
    }
    const int64_t adaptive_charge = charges[0] + charges[2] + charges[3];
    std::vector<int> llr(n), search_llr(n);
    const auto orb_setup = cpu_ns();
    const Basis canonical(code, Frame(code, llr));
    const bool even_code = std::none_of(canonical.moves.begin(), canonical.moves.end(),
                                       [](Word move) { return parity(move); });
    const auto orb_charge = (cpu_ns() - orb_setup + frames - 1) / frames;
    mipp::vector<float> aligned(n);
    std::cout << "arm,cpu_ns,valid,frame_error,payload_errors,codeword_errors,objective,"
                 "erasure,list_incomplete,base_erasure,escalated,improved,invalid_frozen,used_rescue\n";
    for (int index = 0; index < frames; ++index) {
        if (!(std::cin >> hex)) return 1;
        const Word sent = parse_word(hex);
        if (code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (Word x = fixed_zero; x; x &= x - 1) {
            if (llr[first(x)] <= 0) return 1;
        }
        const auto search_frame = [&] {
            search_llr = llr;
            for (Word x = fixed_zero; x; x &= x - 1) search_llr[first(x)] = 0;
            return Frame(code, search_llr);
        };
        for (int offset = 0; offset < arms; ++offset) {
            const int arm = (index + offset) % arms;
            const auto time = cpu_ns();
            auto charge = common_charge;
            if (arm < aff_adaptive) charge += charges[arm];
            if (arm == aff_adaptive) charge += adaptive_charge;
            if (arm == rescue || arm == hybrid_arm) charge += rescue_charge;
            if (arm == hybrid_arm || arm == scl4_dai) charge += charges[aff4];
            if (arm == orb_arm) charge += orb_charge;
            Word hard = 0;
            for (int i = 0; i < n; ++i) if (llr[i] < 0) hard |= bit(i);
            Word word = hard;
            bool failed_crc = false;
            bool escalated = false;
            bool improved = false;
            bool used_rescue = false;
            unsigned invalid_frozen = 0;
            const auto try_rescue = [&] {
                const auto deadline = time + list_ns - charge;
                auto answer = PolarList<2, true>(llr, allowed, deadline, rules.data())
                    .decode(code, hard, frozen_rows);
                const bool no_seed = !answer.certified;
                if ((answer.value * scale >= rescue_gate || no_seed) && cpu_ns() < deadline) {
                    escalated = true;
                    const auto end = std::min(deadline, cpu_ns() + rescue_ns);
                    const auto frame = search_frame();
                    const auto alternative = bounded_osd(frame, Basis(code, frame), n, end,
                                                          true, scale, 32, true, projected_search,
                                                          &answer);
                    if (alternative.value > answer.value) throw std::logic_error("seeded search regressed");
                    improved = alternative.value < answer.value;
                    answer = alternative;
                }
                return std::pair{hard ^ answer.correction, no_seed};
            };
            if (code.syndrome(hard)) {
                if (arm == gcd_arm || arm == dai_arm) {
                    const auto frame = search_frame();
                    word ^= scored_gcd(frame, Basis(code, frame), n,
                                       time + limits[arm] - charge, scale, arm == dai_arm).correction;
                } else if (arm == orb_arm) {
                    const Frame frame(code, llr);
                    word ^= orbgrand(code, frame, even_code, fixed_zero,
                                     time + limits[arm] - charge).correction;
                } else if (arm == projected) {
                    const auto frame = search_frame();
                    word ^= bounded_osd(frame, Basis(code, frame), n,
                                        time + projected_ns - charge, true, scale, 32,
                                        true, projected_search).correction;
                } else if (arm == rescue) {
                    const auto [rescued_word, no_seed] = try_rescue();
                    word = rescued_word;
                    failed_crc = no_seed;
                    used_rescue = true;
                } else {
                    for (int i = 0; i < n; ++i) aligned[i] = llr[i];
                    auto choice = decoders[arm == aff_adaptive || arm == hybrid_arm || arm == scl4_dai ? aff4 : arm]->decode_uci(aligned);
                    invalid_frozen += choice.invalid_frozen;
                    if (arm == aff_adaptive) {
                        for (int next : {2, 3}) {
                            if (choice.crc_pass) break;
                            escalated = true;
                            choice = decoders[next]->decode_uci(aligned);
                            invalid_frozen += choice.invalid_frozen;
                        }
                    }
                    failed_crc = !choice.crc_pass;
                    if (failed_crc && arm == hybrid_arm) {
                        word = try_rescue().first;
                        used_rescue = true;
                    } else if (failed_crc && arm == scl4_dai) {
                        const auto frame = search_frame();
                        word ^= scored_gcd(frame, Basis(code, frame), n,
                                           time + limits[arm] - charge, scale, true).correction;
                    } else if (failed_crc) {
                        const Frame frame(code, llr);
                        word ^= Basis(code, frame).solve(frame.target);
                    } else {
                        word = choice.word;
                    }
                }
            }
            const auto elapsed = cpu_ns() - time + charge;
            if (code.syndrome(word)) {
                std::cerr << "invalid word at frame " << index << " arm " << labels[arm] << '\n';
                return 1;
            }
            const Word error = word ^ sent;
            Cost objective = 0;
            for (Word x = word ^ hard; x; x &= x - 1) objective += std::abs(Cost{llr[first(x)]});
            std::cout << labels[arm] << ',' << elapsed << ",1," << bool(error) << ','
                      << count(nr_uci::transform(error, n) & payload) << ',' << count(error) << ','
                      << objective << ",0,0," << failed_crc << ',' << escalated << ',' << improved << ',' << invalid_frozen << ',' << used_rescue << '\n';
        }
    }
}
