#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "Module/Decoder/Polar/SCL/Decoder_polar_SCL_fast_sys.hpp"
#include "Tools/Code/Polar/API/API_polar_dynamic_intra.hpp"

namespace nr_uci {

using Word = __uint128_t;

constexpr auto transform_masks = [] {
    std::array<Word, 7> masks{};
    for (unsigned bit_index = 0; bit_index < 128; ++bit_index)
        for (unsigned level = 0; level < masks.size(); ++level)
            if (!(bit_index & (1u << level))) masks[level] |= Word{1} << bit_index;
    return masks;
}();

inline Word transform(Word u, int n) {
    for (unsigned level = 0, stride = 1; stride < static_cast<unsigned>(n); ++level, stride *= 2)
        u ^= (u >> stride) & transform_masks[level];
    return u;
}

inline unsigned parity(Word x) {
    return __builtin_parityll(static_cast<uint64_t>(x)) ^
           __builtin_parityll(static_cast<uint64_t>(x >> 64));
}

// Precompute CRC parity-check rows on a mother codeword. Each column is the
// CRC remainder of the unfrozen bits after inverse encoding that input basis bit.
class CrcOnMotherWord {
    std::array<Word, 31> rows{};
    const unsigned degree;

public:
    CrcOnMotherWord(const std::vector<bool>& frozen, unsigned d, uint32_t polynomial) : degree(d) {
        const int n = static_cast<int>(frozen.size());
        if (n < 2 || n > 128 || (n & (n - 1)) || d == 0 || d >= rows.size() ||
            (polynomial >> d) != 1 || !(polynomial & 1u))
            throw std::invalid_argument("unsupported mother code or CRC polynomial");
        for (int k = 0; k < n; ++k) {
            const Word u = transform(Word{1} << k, n);
            uint32_t remainder = 0;
            for (int i = 0; i < n; ++i) {
                if (frozen[i]) continue;
                remainder = (remainder << 1) | bool(u & (Word{1} << i));
                if (remainder & (uint32_t{1} << d)) remainder ^= polynomial;
            }
            for (unsigned j = 0; j < d; ++j) {
                if (remainder & (uint32_t{1} << j)) rows[j] |= Word{1} << k;
            }
        }
    }

    bool accepts(Word x) const {
        for (unsigned j = 0; j < degree; ++j) {
            if (parity(rows[j] & x)) return false;
        }
        return true;
    }
};

using Native = aff3ct::module::Decoder_polar_SCL_fast_sys<
    int, float, aff3ct::tools::API_polar_dynamic_intra<int, float>>;

struct Decision {
    Word word;
    bool crc_pass;
    unsigned invalid_frozen;
};

class FastScl : private Native {
    const CrcOnMotherWord crc;
    const Word frozen_mask;

    static Word make_mask(const std::vector<bool>& frozen) {
        Word mask = 0;
        for (size_t i = 0; i < frozen.size(); ++i)
            if (frozen[i]) mask |= Word{1} << i;
        return mask;
    }

    Word pack(int path) const {
        Word x = 0;
        const auto* hard = this->s[path].data();
        for (int i = 0; i < this->N; ++i) {
            if (hard[i]) x |= Word{1} << i;
        }
        return x;
    }

public:
    FastScl(const std::vector<bool>& frozen, int list, unsigned crc_degree, uint32_t polynomial)
        : Native(std::count(frozen.begin(), frozen.end(), false), static_cast<int>(frozen.size()), list, frozen),
          crc(frozen, crc_degree, polynomial), frozen_mask(make_mask(frozen)) {}

    Decision decode_uci(const mipp::vector<float>& mother_llr) {
        if (mother_llr.size() != static_cast<size_t>(this->N))
            throw std::invalid_argument("expected one aligned mother-code LLR vector");
        this->init_buffers();
        this->_decode(mother_llr.data());
        int best_raw = this->paths[0];
        int best_valid = -1;
        Word chosen = 0;
        unsigned invalid = 0;
        for (int i = 0; i < this->n_active_paths; ++i) {
            const int path = this->paths[i];
            if (this->metrics[path] < this->metrics[best_raw]) best_raw = path;
            if (best_valid >= 0 && this->metrics[path] >= this->metrics[best_valid]) continue;
            const Word word = pack(path);
            if (!crc.accepts(word)) continue;
            if (transform(word, this->N) & frozen_mask) {
                ++invalid;
                continue;
            }
            best_valid = path;
            chosen = word;
        }
        if (best_valid < 0) return {pack(best_raw), false, invalid};
        return {chosen, true, invalid};
    }
};

} // namespace nr_uci
