# A polar-specific baseline reverses the projected OSD result

On the original 2,048 paired 5G NR polar mother-code (128,64) observations, a min-sum successive-cancellation list decoder with list size four made 330 frame errors. Frozen projected v2 made 403–406 and used more CPU in each of four same-host replays. The combined AWGN result includes 1,024 frames each at 1 and 2 dB Eb/N0. All eight batch digests match the original polar panel. This fixture uses the NR reliability ordering and has no CRC or rate matching.

| Decoder | Frame errors | Median aggregate CPU across four runs (ms) |
|---|---:|---:|
| SC | 593 | 20.51 |
| SCL, list 2 | 408 | 32.03 |
| SCL, list 4 | 330 | 54.51 |
| Projected v2 | 403–406 | 60.75 |
| SCL, list 8 | 296 | 94.79 |
| SCL, list 16 | 293 | 158.58 |
| SCL, list 32 | 290 | 278.48 |

SCL4 used 9.97–11.50% less CPU on the paired runs. In the first replay, SCL4 alone decoded 111 frames correctly and projected v2 alone decoded 38 (two-sided exact p = 1.74×10⁻⁹). SCL4 also made fewer errors within each SNR stratum. SCL2 had comparable frame errors at roughly half the projected CPU. In a separate diagnostic replay, running both SCL4 and projected v2 and selecting the lower exact channel cost reduced SCL4's 330 errors to 304. Running both SCL2 and projected v2 reduced 408 errors to 320. These selections exclude a CPU match and motivate spending extra search on a subset of frames.

The C++ port uses min-sum LLR updates, path-metric pruning, rate-zero and repetition constituent shortcuts, and exact channel-cost reranking of the surviving list. It copies path state only when a parent retains two children. Both arms accept an already parity-valid hard decision. SCL uses the existing order-zero fallback if it reaches its deadline. All 57,344 timed outputs were parity-valid with no outer 500 µs ceiling breaches. All SCL lists completed. On each replay, the two full-list settings matched the exhaustive ML cost on 768 observations across three eight-bit polar fixtures. [Tal and Vardy](https://arxiv.org/abs/1206.0050) · [Balatsoukas-Stimming et al.](https://arxiv.org/abs/1401.3753)

Build and replay on the same host with the commands below. The per-run JSON receipts contain the independent paired tests and latency tails. The repeats quantify CPU variation on the same observations. [Host and compiler](ENVIRONMENT.txt) · [First receipt](epyc-result.json) · [Repeat 2](epyc-result-2.json) · [Repeat 3](epyc-result-3.json) · [Repeat 4](epyc-result-4.json)

    sha256sum -c SHA256SUMS
    g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
    python3 benchmark.py ./decode seeds.json original-digests.json new-result.json
