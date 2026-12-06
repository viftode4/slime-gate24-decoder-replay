"""Add weak parity-valid initialization to the frozen submission 09 source."""

import argparse
import hashlib
from pathlib import Path


FROZEN = "e6c242ea1bba7a1c7d3937c155be4107e4dce3639bd78a21f6d6753e9c7ee10d"
INITIALIZER = """
#ifndef UCUP_SEED_STRENGTH
#define UCUP_SEED_STRENGTH 0.20f
#endif

// Sample only the independent coordinates and obtain each parity spin once.
// Use a private random stream so the shared SimCIM schedule is unchanged.
static void sample_initial_word(const Code &code, const vector<float> &llr,
                                uint32_t seed, vector<int> &word) {
    for (int i = 0; i < code.k; ++i) {
        const float exp_weight = expf(-fabsf(llr[i]));
        const float error = exp_weight / (1.f + exp_weight);
        const float draw = .5f * (1.f + uniform(seed));
        word[i] = (llr[i] < 0.f) ^ (draw < error);
    }
    for (int row = 0; row < code.n - code.k; ++row) {
        int parity = 0;
        const auto &check = code.checks[row];
        for (auto i = check.begin(); i != check.end() - 1; ++i) parity ^= word[*i];
        word[code.k + row] = parity;
    }
}

"""


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"source anchor {old!r} must be unique")
    return source.replace(old, new)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    raw = args.baseline.read_bytes()
    if hashlib.sha256(raw).hexdigest() != FROZEN:
        raise ValueError("submission 09 hash mismatch")
    source = replace_once(raw.decode(), "struct Schedule {", INITIALIZER + "struct Schedule {")
    source = replace_once(source, "        uint32_t replica_seed=seed;",
                          "        uint32_t replica_seed=seed;\n"
                          "        vector<int> proposal(code.n);")
    source = replace_once(source, "            seed=random_int(replica_seed);",
                          "            seed=random_int(replica_seed);\n"
                          "            if (code.identity_parity && UCUP_SEED_STRENGTH != 0.f)\n"
                          "                sample_initial_word(code, llr, seed ? seed : 1u, proposal);")
    source = replace_once(source, "                y[i]=.06f*uniform(seed);",
                          "                if (code.identity_parity && UCUP_SEED_STRENGTH != 0.f) {\n"
                          "                    const float anchor = proposal[i] ? -.99f : .99f;\n"
                          "                    x[i] += UCUP_SEED_STRENGTH * (anchor - x[i]);\n"
                          "                }\n"
                          "                y[i]=.06f*uniform(seed);")
    args.candidate.write_text(source)


if __name__ == "__main__":
    main()
