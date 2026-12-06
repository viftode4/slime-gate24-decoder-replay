#pragma once

#include "Tools/Code/Polar/API/API_polar_dynamic_intra.hpp"

namespace nr_uci {

// Match the native SPC parity calculation's ordered "LLR < 0" predicate.
// Store a bit in the sign position, the format consumed by AFF3CT's SIMD API.
inline mipp::reg ordered_hard_decision(const mipp::reg& llr) {
    const auto negative = mipp::cmplt<float>(llr, mipp::set0<float>());
    const auto mask = mipp::toreg<mipp::N<float>()>(negative);
    return mipp::andb<float>(mask, mipp::set1<float>(-0.0f));
}

using OrderedHardApi = aff3ct::tools::API_polar_dynamic_intra<
    int, float,
    aff3ct::tools::f_LLR<float>, aff3ct::tools::g_LLR<int, float>,
    aff3ct::tools::g0_LLR<float>, aff3ct::tools::h_LLR<int, float>, aff3ct::tools::xo_STD<int>,
    aff3ct::tools::f_LLR_i<float>, aff3ct::tools::g_LLR_i<int, float>,
    aff3ct::tools::g0_LLR_i<float>, ordered_hard_decision>;

} // namespace nr_uci
