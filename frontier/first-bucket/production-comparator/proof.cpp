#include "uci_fast_scl.hpp"

#include <cassert>
#include <iostream>
#include <limits>
#include <random>

using nr_uci::Word;

Word encode(Word payload, const std::vector<bool>& frozen, unsigned degree, uint32_t polynomial) {
    const auto n = static_cast<int>(frozen.size());
    const auto k = std::count(frozen.begin(), frozen.end(), false);
    const Word shifted = payload << degree;
    Word remainder = shifted;
    for (int i = k - 1; i >= static_cast<int>(degree); --i)
        if (remainder & (Word{1} << i)) remainder ^= Word{polynomial} << (i - degree);
    const Word with_crc = shifted | remainder;
    int j = k;
    Word u = 0;
    for (int i = 0; i < n; ++i)
        if (!frozen[i] && (with_crc & (Word{1} << --j))) u |= Word{1} << i;
    return nr_uci::transform(u, n);
}

double cost(const mipp::vector<float>& llr, Word x) {
    double sum = 0;
    for (size_t i = 0; i < llr.size(); ++i)
        if (bool(x & (Word{1} << i)) != (llr[i] < 0)) sum += std::abs(llr[i]);
    return sum;
}

int main() {
    std::mt19937 rng(4815519);
    std::normal_distribution<float> noise(0.f, 1.8f);
    constexpr int n = 64;
    std::vector<bool> toy(n, true);
    for (int i : {15, 29, 48, 63}) toy[i] = false;
    nr_uci::FastScl exhaustive(toy, 16, 1, 0x3);
    nr_uci::CrcOnMotherWord toy_crc(toy, 1, 0x3);
    mipp::vector<float> llr(n);
    for (int t = 0; t < 512; ++t) {
        const Word sent = encode(rng() % 8, toy, 1, 0x3);
        for (int i = 0; i < n; ++i)
            llr[i] = ((sent & (Word{1} << i)) ? -1.f : 1.f) + noise(rng);
        const auto decision = exhaustive.decode_uci(llr);
        assert(decision.crc_pass && toy_crc.accepts(decision.word));
        double best = std::numeric_limits<double>::infinity();
        for (unsigned a = 0; a < 8; ++a) best = std::min(best, cost(llr, encode(a, toy, 1, 0x3)));
        assert(std::abs(cost(llr, decision.word) - best) <= 1e-5);
    }

    // TS 38.212 reliability ranks below 64, least reliable first. K = 43.
    const std::array<int, 64> order{
        0,1,2,4,8,16,32,3,5,9,6,17,10,18,12,33,20,34,24,36,7,11,40,19,13,48,14,21,35,26,37,25,
        22,38,41,28,42,49,44,50,15,52,23,56,27,39,29,43,30,45,51,46,53,54,57,58,60,31,47,55,59,61,62,63
    };
    std::vector<bool> uci(n, true);
    for (auto it = order.end() - 43; it != order.end(); ++it) uci[*it] = false;
    nr_uci::FastScl scl4(uci, 4, 11, 0xe21);
    nr_uci::FastScl scl8(uci, 8, 11, 0xe21);
    for (int t = 0; t < 128; ++t) {
        const Word sent = encode(rng(), uci, 11, 0xe21);
        for (int i = 0; i < n; ++i)
            llr[i] = (sent & (Word{1} << i)) ? -10.f : 10.f;
        for (auto* arm : {&scl4, &scl8}) {
            const auto answer = arm->decode_uci(llr);
            assert(answer.crc_pass && answer.word == sent);
        }
    }

    unsigned known_erasures = 0;
    nr_uci::CrcOnMotherWord uci_crc(uci, 11, 0xe21);
    for (int t = 0; t < 256; ++t) {
        const Word sent = encode(rng(), uci, 11, 0xe21);
        for (int i = 0; i < n; ++i)
            llr[i] = ((sent & (Word{1} << i)) ? -1.f : 1.f) + noise(rng);
        for (auto* arm : {&scl4, &scl8}) {
            const auto answer = arm->decode_uci(llr);
            assert(answer.crc_pass == uci_crc.accepts(answer.word));
            known_erasures += !answer.crc_pass;
        }
    }
    assert(known_erasures > 0);
    std::cout << "512 exhaustive controls, 256 noiseless UCI decodes and 512 noisy UCI decodes passed. "
                 "Noisy erasures: " << known_erasures << '\n';
}
