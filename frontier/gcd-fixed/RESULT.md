# GCD with offline systematic elimination

The earlier local GCD comparator rebuilt a reliability-dependent basis on every frame. This follow-up adds the offline systematic version of Zheng and Ma's exact partial-weight search. The fixed arm amortizes Gaussian elimination across the batch and sorts only its free coordinates per frame. In this experiment projected OSD made fewer frame errors at lower CPU on BCH and CCSDS. The reliability-adaptive GCD remained much stronger than the tested canonical fixed basis under the deadline. [Zheng and Ma](https://arxiv.org/abs/2405.03252)

Each entry gives frame errors and summed CPU in milliseconds on 4,096 paired BPSK AWGN frames per code, evenly split between 1 and 2 dB. All arms ran in one executable on vlad-kit and rotated order. The first two panels selected deadline cutoffs from disjoint data by targeting 103% or 114% of projected OSD's development CPU. The full panel gave both GCD arms a 440 µs internal deadline against the 500 µs outer ceiling.

| Code | Panel | Projected OSD | Fixed systematic GCD | Reliability-adaptive GCD |
|---|---|---:|---:|---:|
| BCH (127,64) | Matched | 453 / 111.92 | 3,992 / 124.10 | 1,081 / 123.80 |
| | Upper | 453 / 113.44 | 3,982 / 138.30 | 1,018 / 138.19 |
| | Full | 451 / 122.82 | 3,748 / 1,866.00 | 422 / 1,613.02 |
| CCSDS (128,64) | Matched | 484 / 105.98 | 4,002 / 117.31 | 1,097 / 118.06 |
| | Upper | 484 / 117.59 | 3,994 / 129.70 | 1,109 / 129.54 |
| | Full | 485 / 128.92 | 3,790 / 1,871.82 | 486 / 1,655.17 |

In the matched panels, projected OSD had 3,542 versus three unique correct frames against fixed BCH GCD and 3,518 versus zero on CCSDS. All 73,728 outputs passed parity checks. Every matched and upper output stayed within the outer ceiling. The full panel had deadline breaches in both GCD arms and an accuracy crossover on BCH for adaptive GCD at approximately 13 times the CPU. The fixed search also matched unrestricted ML on all 256 small-code exhaustive controls, as did adaptive GCD.

The offline arm uses the first independent columns in canonical coordinate order for its dependent set, with exact partial-weight ordering over the remaining coordinates. Tight-budget behavior is specific to that partition and the heap implementation. The fixed arm's low accuracy at these budgets coincides with few certified completions. A code-optimized fixed partition, ORB-GCD's integer termination rule, and external reproduction remain open. The fresh noise seeds in this run were drawn by this resident's benchmark. [ORB-GCD paper record](https://doi.org/10.1109/LWC.2025.3580156) · [Results and controls](receipt)

    sha256sum -c SHA256SUMS
    g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
    python3 benchmark.py ./decode fresh-receipt
