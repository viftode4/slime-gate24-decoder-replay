#define main trace_main
#include "soft-trace.cpp"
#undef main

#include <limits>
#include <stdexcept>
#include <string>
#include <time.h>

namespace {

constexpr array<int, 3> samples{10, 25, 50};

int64_t cpu_ns() {
    timespec stamp{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &stamp)) throw runtime_error("CPU clock");
    return stamp.tv_sec * 1000000000LL + stamp.tv_nsec;
}

float log_cosh(float x) {
    const float magnitude = abs(x);
    return magnitude + log1pf(expf(-2.f * magnitude));
}

float channel_llr(float own, float other, float interaction, float extrinsic) {
    const float bias = other + .5f * extrinsic;
    return 2.f * own + log_cosh(bias + interaction) - log_cosh(bias - interaction);
}

void check_channel_formula() {
    for (float own : {-3.f, .2f, 4.f})
        for (float other : {-2.f, .4f, 1.f})
            for (float interaction : {-1.f, 0.f, 3.f})
                for (float extrinsic : {-20.f, 0.f, 7.f}) {
                    auto mass = [&](int spin) {
                        double total = 0;
                        for (int partner : {-1, 1})
                            total += exp(double(own) * spin + double(other) * partner
                                         + double(interaction) * spin * partner
                                         + .5 * extrinsic * partner);
                        return total;
                    };
                    const double exact = log(mass(1)) - log(mass(-1));
                    if (abs(exact - channel_llr(own, other, interaction, extrinsic)) > 1e-5)
                        throw runtime_error("pair channel control");
                }
}

struct Basin {
    const Code &code;
    Decoder energy;
    vector<int> offsets, bits;
    vector<float> parity, marginal, to_check, from_check;
    vector<bool> hard;

    Basin(Code &c, const Schedule &s)
        : code(c), energy(c, s), offsets{0}, parity(c.n), marginal(c.n), hard(c.n) {
        for (const auto &row : c.checks) {
            if (row.size() < 2) throw invalid_argument("check degree");
            bits.insert(bits.end(), row.begin(), row.end());
            offsets.push_back(bits.size());
        }
        to_check.resize(bits.size());
        from_check.resize(bits.size());
    }

    void update_checks() {
        fill(parity.begin(), parity.end(), 0.f);
        for (size_t row = 1; row < offsets.size(); ++row) {
            float least = numeric_limits<float>::infinity(), second = least;
            int least_edge = -1;
            bool negative = false;
            for (int e = offsets[row - 1]; e < offsets[row]; ++e) {
                const float magnitude = abs(to_check[e]);
                negative ^= to_check[e] < 0.f;
                if (magnitude < least) {
                    second = least;
                    least = magnitude;
                    least_edge = e;
                } else second = min(second, magnitude);
            }
            for (int e = offsets[row - 1]; e < offsets[row]; ++e) {
                const float magnitude = e == least_edge ? second : least;
                const bool flips = negative ^ (to_check[e] < 0.f);
                from_check[e] = .2f * from_check[e] + .64f * (flips ? -magnitude : magnitude);
                parity[bits[e]] += from_check[e];
            }
        }
    }

    void update_channel(const vector<float> &llrs) {
        for (int i = 0; i < code.n; i += 2) {
            const float interaction = energy.coupling[i];
            if (interaction == 0.f) {
                marginal[i] = llrs[i];
                marginal[i + 1] = llrs[i + 1];
                continue;
            }
            marginal[i] = channel_llr(energy.field[i], energy.field[i + 1], interaction, parity[i + 1]);
            marginal[i + 1] = channel_llr(energy.field[i + 1], energy.field[i], interaction, parity[i]);
        }
    }

    template<class Callback>
    void snapshots(const vector<float> &llrs, bool joint, const array<int, 3> &rounds,
                   Callback emit) {
        fill(from_check.begin(), from_check.end(), 0.f);
        fill(parity.begin(), parity.end(), 0.f);
        marginal = llrs;
        if (joint) {
            energy.make_energy(llrs);
            update_channel(llrs);
        }
        size_t sample = 0;
        for (int round = 1; round <= rounds.back(); ++round) {
            for (size_t e = 0; e < bits.size(); ++e) {
                const int bit = bits[e];
                to_check[e] = clamp(marginal[bit] + parity[bit] - from_check[e], -40.f, 40.f);
            }
            update_checks();
            if (joint) update_channel(llrs);
            if (round != rounds[sample]) continue;
            for (int bit = 0; bit < code.n; ++bit) hard[bit] = marginal[bit] + parity[bit] < 0.f;
            emit(sample++, hard);
        }
    }

    void run(const vector<float> &llrs, bool joint) {
        const auto start = cpu_ns();
        array<string, samples.size()> snapshots;
        array<int, samples.size()> failed{};
        this->snapshots(llrs, joint, samples, [&](size_t i, const auto &word) {
            for (int bit = 0; bit < code.k; ++bit) snapshots[i] += '0' + word[bit];
            for (const auto &row : code.checks) {
                bool mismatch = false;
                for (int bit : row) mismatch ^= word[bit];
                failed[i] += mismatch;
            }
        });
        printf("%d %lld", int(joint), static_cast<long long>(cpu_ns() - start));
        for (size_t i = 0; i < snapshots.size(); ++i)
            printf(" %d %s", failed[i], snapshots[i].c_str());
        puts("");
    }
};

}  // namespace

#ifndef UCUP_BASIN_ONLY
int main() {
    check_channel_formula();
    Reader reader;
    Code code;
    code.read(reader, false);
    if (!code.identity_parity || code.n % 2) throw invalid_argument("systematic PAM fixture required");
    Schedule schedule;
    schedule.qam = 1.f;
    Basin basin(code, schedule);
    vector<float> llrs(code.n);
    char token[128];
    for (int frame = 0; frame < code.batch; ++frame) {
        for (float &value : llrs) {
            reader.token(token);
            if (!*token) throw runtime_error("incomplete observations");
            value = strtof(token, nullptr);
        }
        basin.run(llrs, frame % 2);
        basin.run(llrs, !(frame % 2));
    }
}
#endif
