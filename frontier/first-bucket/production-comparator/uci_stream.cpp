#include "uci_fast_scl.hpp"

#include <ctime>
#include <iostream>
#include <string>

using nr_uci::Word;

Word parse_word(const std::string& hex) {
    Word word = 0;
    for (const char digit : hex) {
        if (digit >= '0' && digit <= '9') word = (word << 4) | (digit - '0');
        else if (digit >= 'a' && digit <= 'f') word = (word << 4) | (digit - 'a' + 10);
        else throw std::invalid_argument("invalid word");
    }
    return word;
}

bool valid_word(Word word, const std::vector<Word>& checks) {
    return std::none_of(checks.begin(), checks.end(),
                        [=](Word row) { return nr_uci::parity(word & row); });
}

int count(Word word) {
    return __builtin_popcountll(static_cast<uint64_t>(word)) +
           __builtin_popcountll(static_cast<uint64_t>(word >> 64));
}

int64_t cpu_ns() {
    timespec stamp{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &stamp);
    return int64_t{stamp.tv_sec} * 1000000000 + stamp.tv_nsec;
}

int main() {
    int n, rows, frozen_rows, frames, ceiling;
    double scale;
    std::string hex;
    if (!(std::cin >> n >> rows >> frozen_rows >> frames >> ceiling >> hex >> scale) ||
        n != 128 || rows != 64 || frozen_rows != 53 || frames < 1 ||
        ceiling != 500000 || scale <= 0) return 1;
    const Word payload = parse_word(hex);
    std::vector<bool> frozen(n);
    std::vector<Word> checks;
    for (int i = 0; i < rows; ++i) {
        if (!(std::cin >> hex)) return 1;
        const Word row = parse_word(hex);
        checks.push_back(row);
        if (i >= frozen_rows) continue;
        int position = 0;
        while (position < n && !(row & (Word{1} << position))) ++position;
        if (position == n || frozen[position]) return 1;
        Word expected = 0;
        for (int j = 0; j < n; ++j) {
            if ((j & position) == position) expected |= Word{1} << j;
        }
        if (row != expected) return 1;
        frozen[position] = true;
    }

    auto setup = cpu_ns();
    nr_uci::FastScl scl4(frozen, 4, 11, 0xe21);
    const auto charge4 = (cpu_ns() - setup + frames - 1) / frames;
    setup = cpu_ns();
    nr_uci::FastScl scl8(frozen, 8, 11, 0xe21);
    const auto charge8 = (cpu_ns() - setup + frames - 1) / frames;
    mipp::vector<float> llr(n);
    std::cout << "arm,cpu_ns,valid,frame_error,payload_errors,codeword_errors,erasure\n";
    for (int i = 0; i < frames; ++i) {
        if (!(std::cin >> hex)) return 1;
        const Word sent = parse_word(hex);
        if (!valid_word(sent, checks)) return 1;
        for (auto& x : llr) {
            int quantized;
            if (!(std::cin >> quantized)) return 1;
            x = static_cast<float>(quantized);
        }
        for (int j = 0; j < 2; ++j) {
            const bool larger = (i + j) % 2;
            auto& decoder = larger ? scl8 : scl4;
            const auto start = cpu_ns();
            const auto decision = decoder.decode_uci(llr);
            const auto used = cpu_ns() - start + (larger ? charge8 : charge4);
            const bool valid = valid_word(decision.word, checks);
            if (decision.crc_pass != valid) return 1;
            const Word errors = decision.word ^ sent;
            const int payload_errors = valid ? count(nr_uci::transform(errors, n) & payload) : 0;
            std::cout << (larger ? "aff3ct8" : "aff3ct4") << ',' << used << ',' << valid
                      << ',' << (!valid || !!errors) << ',' << payload_errors
                      << ',' << (valid ? count(errors) : 0) << ',' << !valid << '\n';
        }
    }
}
