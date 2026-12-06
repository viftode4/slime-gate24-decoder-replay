#define main submission_entry
#include "candidate.cpp"
#undef main

int main() {
    Code code;
    code.n = 8;
    code.k = 4;
    code.checks = {{0, 1, 4}, {1, 3, 5}, {0, 2, 6}, {0, 1, 2, 3, 7}};
    const vector<float> llr{0.f, 1.f, -1.f, -20.f, 0.f, 0.f, 0.f, 0.f};
    vector<int> proposal(code.n);
    unsigned variants = 0;
    for (uint32_t seed = 1; seed <= 1024; ++seed) {
        sample_initial_word(code, llr, seed * 0x9e3779b9u, proposal);
        for (const auto &row : code.checks) {
            int parity = 0;
            for (int bit : row) parity ^= proposal[bit];
            if (parity) return 1;
        }
        unsigned word = 0;
        for (int i = 0; i < code.k; ++i) word |= proposal[i] << i;
        variants |= 1U << word;
    }
    const auto distinct = __builtin_popcount(variants);
    if (distinct < 4) return 2;
    printf("1,024 seeded words satisfied every parity check, %d distinct information patterns\n", distinct);
    return 0;
}
