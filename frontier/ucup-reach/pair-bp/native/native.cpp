#define UCUP_BASIN_ONLY
#include "pair.cpp"

#include <fstream>
#include <iostream>

namespace {

class PamSelector {
    const Code &code;
    const double scale;
    vector<array<double, 4>> costs;
    vector<bool> candidate;
    double best_cost = 0;

public:
    vector<bool> best;

    explicit PamSelector(const Code &c)
        : code(c), scale(.1 * pow(10., .1 * c.snr)), costs(c.n / 2),
          candidate(c.n), best(c.n) {}

    void reset(const vector<double> &llrs, const vector<bool> &vote) {
        const double bias = 8 * scale;
        for (size_t symbol = 0; symbol < costs.size(); ++symbol) {
            const size_t i = 2 * symbol;
            const double z = copysign(acosh(.5 * (exp(max(0., llrs[i + 1] + bias)) + 1)), llrs[i]);
            const double recovered = z + log1p(exp(z - bias)) - log1p(exp(-z - bias));
            if (abs(recovered - llrs[i]) > .03 + .003 * abs(llrs[i]))
                throw runtime_error("PAM LLR mismatch");
            const double y = z / (4 * scale);
            auto objective = [&](int bits) {
                const int level = (bits & 1 ? -1 : 1) * (bits & 2 ? 1 : 3);
                const double error = level - y;
                return scale * error * error;
            };
            const double reference = objective(vote[i] + 2 * vote[i + 1]);
            for (int bits = 0; bits < 4; ++bits) costs[symbol][bits] = objective(bits) - reference;
        }
        best = vote;
        best_cost = -1.;
    }

    const vector<bool> &consider(const vector<bool> &hard) {
        for (int i = 0; i < code.k; ++i) candidate[i] = hard[i];
        for (size_t check = 0; check < code.checks.size(); ++check) {
            bool parity = false;
            const auto &row = code.checks[check];
            for (size_t j = 0; j + 1 < row.size(); ++j) parity ^= candidate[row[j]];
            candidate[code.k + check] = parity;
        }
        double cost = 0;
        for (size_t symbol = 0; symbol < costs.size(); ++symbol)
            cost += costs[symbol][candidate[2 * symbol] + 2 * candidate[2 * symbol + 1]];
        if (cost < best_cost) {
            best_cost = cost;
            best = candidate;
        }
        return candidate;
    }
};

int information_errors(const vector<bool> &word, const vector<bool> &truth, int count) {
    int errors = 0;
    for (int i = 0; i < count; ++i) errors += word[i] != truth[i];
    return errors;
}

void read_valid_word(istream &file, vector<bool> &word, const Code &code) {
    for (int i = 0; i < code.n; ++i) {
        char bit = 0;
        if (!(file >> bit) || (bit != '0' && bit != '1')) throw runtime_error("missing codeword");
        word[i] = bit == '1';
    }
    for (const auto &row : code.checks) {
        bool parity = false;
        for (int i : row) parity ^= word[i];
        if (parity) throw runtime_error("invalid input codeword");
    }
}

}  // namespace

int main(int argc, char **argv) {
    if (argc < 4) throw invalid_argument("usage: native VOTES TRUTH JOINT_ROUNDS...");
    check_channel_formula();
    ifstream votes(argv[1]), labels(argv[2]);
    Reader reader;
    Code code;
    code.read(reader, false);
    if (!code.identity_parity || code.n % 2) throw invalid_argument("systematic PAM fixture required");
    vector<bool> vote(code.n), truth(code.n);
    vector<float> llrs(code.n);
    vector<double> precise(code.n);
    vector<array<int, 3>> arms{samples};
    for (int i = 3; i < argc; ++i) {
        const int rounds = stoi(argv[i]);
        if (rounds < 5 || rounds > 50) throw invalid_argument("round count");
        arms.push_back({rounds / 5, rounds / 2, rounds});
    }
    Schedule schedule;
    schedule.qam = 1.f;
    Basin basin(code, schedule);
    PamSelector selector(code);
    puts("frame,arm,rounds,cpu_ns,vote_errors,errors,reach");
    char token[128];
    for (int frame = 0; frame < code.batch; ++frame) {
        for (int i = 0; i < code.n; ++i) {
            reader.token(token);
            if (!*token) throw runtime_error("incomplete observations");
            precise[i] = strtod(token, nullptr);
            llrs[i] = static_cast<float>(precise[i]);
        }
        read_valid_word(votes, vote, code);
        read_valid_word(labels, truth, code);
        const int vote_errors = information_errors(vote, truth, code.k);
        for (size_t index = 0; index < arms.size(); ++index) {
            const size_t arm = (index + frame) % arms.size();
            array<vector<bool>, 3> candidates;
            int reach = code.k;
            const auto started = cpu_ns();
            selector.reset(precise, vote);
            basin.snapshots(llrs, arm != 0, arms[arm], [&](size_t i, const auto &hard) {
                candidates[i] = selector.consider(hard);
            });
            const auto elapsed = cpu_ns() - started;
            for (const auto &candidate : candidates)
                reach = min(reach, information_errors(candidate, truth, code.k));
            const int errors = information_errors(selector.best, truth, code.k);
            printf("%d,%zu,%d,%lld,%d,%d,%d\n", frame, arm, arms[arm].back(),
                   static_cast<long long>(elapsed), vote_errors, errors, reach);
        }
    }
    char extra;
    if (votes >> extra || labels >> extra) throw runtime_error("excess codewords");
}
