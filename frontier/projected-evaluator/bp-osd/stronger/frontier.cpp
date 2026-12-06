#define UCUP_FRONTIER
#include "compare.cpp"
#ifdef UCUP_PROJECTED
#include "projected.hpp"
#include "lcosd.hpp"
#include "skipping.hpp"
#endif

// Li et al., ITW 2024, Algorithm 1. Use the same exact scorer and
// admissible lower bound as the capped arm.
Answer li_os_osd(const Frame& frame, const Basis& basis, int n, double scale, int64_t deadline) {
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    Word free_mask = 0;
    for (int i : basis.free_bits) free_mask |= bit(i);
    double expected_pivot_cost = 0;
    for (int i = 0; i < n; ++i) {
        if (!(free_mask & bit(i))) {
            const double w = frame.weight[i];
            expected_pivot_cost += w / (1 + std::exp(scale * w));
        }
    }

    const int k = basis.moves.size();
    Cost minimum_free_cost = 0;
    if (!k || !best.value || best.value < expected_pivot_cost + frame.weight[basis.free_bits[0]]) {
        return best;
    }
    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    auto visit = [&](auto&& recurse, int first_rank, int remaining, Cost paid, Word guess) -> void {
        for (int i = first_rank; i <= k - remaining; ++i) {
            const Cost weight = paid + frame.weight[basis.free_bits[i]];
            if (weight >= best.value) break;
            const Word correction = guess ^ basis.moves[i];
            if (remaining > 1) {
                recurse(recurse, i + 1, remaining - 1, weight, correction);
            } else if (lower(correction) < best.value) {
                ++best.work;
                best.consider(correction, cost.dense(correction));
            }
        }
    };
    for (int order = 1; order <= std::min(3, k); ++order) {
        minimum_free_cost += frame.weight[basis.free_bits[order - 1]];
        if (best.value < expected_pivot_cost + minimum_free_cost) break;
        for (int i = 0; i <= k - order; ++i) {
            const Cost weight = frame.weight[basis.free_bits[i]];
            if (weight >= best.value) break;
            if (cpu_ns() >= deadline) return best;
            const Word correction = center ^ basis.moves[i];
            if (order > 1) {
                visit(visit, i + 1, order - 1, weight, correction);
            } else if (lower(correction) < best.value) {
                ++best.work;
                best.consider(correction, cost.dense(correction));
            }
        }
        if (order == 2) best.osd2_complete = true;
    }
    return best;
}

Answer scored_gcd(const Frame& frame, const Basis& basis, int n, int64_t deadline) {
    const Word center = basis.solve(frame.target);
    Answer best{center, frame.cost(center)};
    if (!best.value || basis.moves.empty()) return best;
    const CostTable cost(frame, n);
    const QuantizedBound lower(frame, n);
    std::priority_queue<Guess, std::vector<Guess>, std::greater<Guess>> queue;
    queue.push({frame.weight[basis.free_bits[0]], 0, center ^ basis.moves[0]});
    while (!queue.empty() && queue.top().partial < best.value) {
        if ((best.work % 32 == 0) && cpu_ns() >= deadline) return best;
        const Guess current = queue.top();
        queue.pop();
        ++best.work;
        if (lower(current.correction) < best.value) {
            best.consider(current.correction, cost.dense(current.correction));
        }
        const size_t next = current.last + 1;
        if (next == basis.moves.size()) continue;
        const Cost extra = frame.weight[basis.free_bits[next]];
        const Word extended = current.correction ^ basis.moves[next];
        const Cost shifted = current.partial + extra - frame.weight[basis.free_bits[current.last]];
        if (shifted < best.value) {
            queue.push({shifted, next, extended ^ basis.moves[current.last]});
        }
        if (current.partial + extra < best.value) {
            queue.push({current.partial + extra, next, extended});
        }
    }
    best.certified = true;
    return best;
}

// Enumerate distinct ranks by composite logistic weight, then Hamming
// weight, following the reference one-line ORBGRAND intercept and schedule.
Answer orbgrand(const Code& code, const Frame& frame, bool even_code, int64_t deadline) {
    const int n = code.n;
    std::array<Syndrome, max_bits> columns{};
    for (int i = 0; i < n; ++i) columns[i] = code.column[frame.order[i]];
    const int midpoint_rank = (n - 1) / 2;
    const Cost smallest = frame.weight[frame.order[0]];
    const Cost delta = frame.weight[frame.order[midpoint_rank]] - smallest;
    const Cost intercept = delta > 0
        ? std::max(Cost{0}, (smallest * midpoint_rank + delta / 2) / delta - 1) : 0;
    const Cost max_sum = intercept * n + n * (n + 1) / 2;
    const int required_parity = even_code ? parity(frame.hard) : 0;
    uint64_t work = 1;
    Word hit = 0;
    bool timed_out = false;
    auto visit = [&](auto&& recurse, int first_rank, int remaining, int rank_sum,
                     Syndrome syndrome, Word correction) -> bool {
        if (remaining == 1) {
            if ((++work % 64 == 0) && cpu_ns() >= deadline) {
                timed_out = true;
                return true;
            }
            if ((syndrome ^ columns[rank_sum - 1]) != frame.target) return false;
            hit = correction | bit(frame.order[rank_sum - 1]);
            return true;
        }
        const int suffix_max = (remaining - 1) * (2 * n - remaining + 2) / 2;
        const int end = (rank_sum - remaining * (remaining - 1) / 2) / remaining;
        for (int i = std::max(first_rank, rank_sum - suffix_max); i <= end; ++i) {
            if (recurse(recurse, i + 1, remaining - 1, rank_sum - i,
                        syndrome ^ columns[i - 1], correction | bit(frame.order[i - 1]))) {
                return true;
            }
        }
        return false;
    };
    for (Cost sum = intercept + 1; sum <= max_sum && !timed_out; ++sum) {
        if (cpu_ns() >= deadline) break;
        for (int w = even_code && !required_parity ? 2 : 1; w <= n; w += even_code ? 2 : 1) {
            const Cost rank_sum = sum - intercept * w;
            if (rank_sum < w * (w + 1) / 2) break;
            if (rank_sum > w * (2 * n - w + 1) / 2) continue;
            if (visit(visit, 1, w, rank_sum, 0, 0)) {
                if (!timed_out) return {hit, frame.cost(hit), work};
                break;
            }
        }
    }
    // A code-valid order-zero fallback also makes abandoned guesses visible
    // without dropping difficult frames from paired statistics.
    const Basis basis(code, frame);
    const Word center = basis.solve(frame.target);
    return {center, frame.cost(center), work};
}

int main(int argc, char** argv) {
    #ifdef UCUP_PROJECTED
    constexpr int arms = 14;
#else
    constexpr int arms = 4;
#endif
    if (argc != 1 + arms && argc != 1 + 2 * arms) return 1;
    std::array<int64_t, arms> limits;
    std::array<int64_t, arms> published_fast_limits;
    for (int j = 0; j < arms; ++j) {
        limits[j] = std::stoll(argv[1 + j]);
        published_fast_limits[j] = argc == 1 + 2 * arms ? std::stoll(argv[1 + arms + j]) : limits[j];
    }
    int n, rows, frames;
    int64_t ceiling;
    std::string input;
    double scale;
    if (!(std::cin >> n >> rows >> frames >> ceiling >> input >> scale)) return 1;
    if (n < 2 || n > max_bits || rows < 1 || rows > 64 || frames < 1 || scale <= 0) return 1;
    for (int j = 0; j < arms; ++j) {
        if (published_fast_limits[j] < 0 || limits[j] < published_fast_limits[j] ||
            limits[j] > ceiling - 10000) return 1;
    }
    const Word information = parse_word(input);
    std::vector<Word> checks;
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> input)) return 1;
        checks.push_back(parse_word(input));
    }
    auto began = cpu_ns();
    const Code code(n, checks);
    const int64_t common_charge = (cpu_ns() - began + frames - 1) / frames;
    std::vector<int> llr(n);
    began = cpu_ns();
    const Basis canonical(code, Frame(code, llr));
    const bool even_code = std::none_of(canonical.moves.begin(), canonical.moves.end(),
                                       [](Word move) { return parity(move); });
    const int64_t orb_charge = (cpu_ns() - began + frames - 1) / frames;
    constexpr const char* labels[] = {"capped", "li_os_osd3", "gcd", "orbgrand", "projected", "lc_osd2_dai", "lc_osd4_dai", "fosd_step_8", "fosd_step_16", "pnc_psc", "li_psc", "fosd_step_32", "fosd_step_64", "fosd_step_128"};
    std::cout << "arm,cpu_ns,valid,frame_error,info_errors,bit_errors,objective,work,certified,osd2_complete\n";
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> input)) return 1;
        const Word sent = parse_word(input);
        if ((sent & ~code.all) || code.syndrome(sent)) return 1;
        for (int& x : llr) if (!(std::cin >> x)) return 1;
        for (int j = 0; j < arms; ++j) {
            const int arm = (i + j) % arms;
            const int64_t charge = common_charge + (arm == 3 ? orb_charge : 0);
            const int64_t start = cpu_ns();
            const Frame frame(code, llr);
            const int64_t deadline = start + (i % 2 ? limits[arm] : published_fast_limits[arm]) - charge;
            Answer answer{0, 0, 0, true, true};
            if (frame.target) {
                if (arm == 3) {
                    answer = orbgrand(code, frame, even_code, deadline);
                } else {
                    const Basis basis(code, frame);
#ifdef UCUP_PROJECTED
                    if (arm >= 7) {
                        // FOSD's beta is 4.3 in its 7-bit metric units. The
                        // paper does not give a bin width, so test two.
                        constexpr double bins_per_bpsk_unit[] = {8, 16, 0, 0, 32, 64, 128};
                        const double bins = bins_per_bpsk_unit[arm - 7];
                        const double penalty = bins ? 4.3 * 65536 / bins : 0;
                        answer = skipping_osd(frame, basis, n, scale, deadline, penalty, arm == 10);
                    } else if (arm == 6) {
                        answer = lc_osd<4>(frame, basis, n, scale, deadline);
                    } else if (arm == 5) {
                        answer = lc_osd<2>(frame, basis, n, scale, deadline);
                    } else if (arm == 4) {
                        answer = bounded_osd(frame, basis, n, std::min(deadline, start + 255000),
                                             true, scale, 32, true, projected_triples);
                    } else
#endif
                    if (arm == 0) {
                        answer = bounded_osd(frame, basis, n, std::min(deadline, start + 255000),
                                             true, scale, 32, true);
                    } else if (arm == 1) {
                        answer = li_os_osd(frame, basis, n, scale, deadline);
                    } else {
                        answer = scored_gcd(frame, basis, n, deadline);
                    }
                }
            }
            const Word decoded = frame.hard ^ answer.correction;
            const bool valid = !code.syndrome(decoded);
            const auto used = cpu_ns() - start + charge;
            const Word errors = decoded ^ sent;
            std::cout << labels[arm] << ',' << used << ',' << valid << ',' << !!errors << ','
                      << count(errors & information) << ',' << count(errors) << ',' << answer.value
                      << ',' << answer.work << ',' << answer.certified << ',' << answer.osd2_complete << '\n';
        }
    }
}
