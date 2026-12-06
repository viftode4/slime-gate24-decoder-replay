# GCD-based polar constituents

The benchmark extends fast SCL4 with exact GCD at generic polar constituents of lengths 4, 8 and 16 and dimensions 2 through 10. The common rate-zero, repetition, rate-one and SPC shortcuts are retained. The generic node uses a precomputed systematic generator, guesses its free-coordinate flips in increasing soft weight and bounds the remaining search by the fourth surviving metric. The shared-bound arm uses one fourth-best metric across all parent paths as in the early-stopping principle of Zheng and Ma. It visits parents serially in increasing path metric. The node selection uses length and dimension limits. Their paper instead estimates GCD work offline to choose the pruned tree. [Zheng and Ma, § IV](https://arxiv.org/html/2405.03252)

| Decoder | Frame errors | CPU ms | p95 µs |
| --- | ---: | ---: | ---: |
| Rate-1/SPC accelerated SCL4 | 5,345 | 573.40 | 23.73 |
| Small exhaustive multi-bit SCL4 | 5,320 | 610.67 | 25.21 |
| GCD constituent with per-parent bound | 5,306 | 1,436.13 | 60.26 |
| GCD constituent with shared bound | 5,306 | 1,000.27 | 44.05 |
| Frozen selective | 5,277 | 551.96 | 51.45 |

The arms ran in rotation on identical 32,768 CRC-free NR polar (128,64) observations on vlad-kit. All 32 batch digests match the earlier same-host fixture. The shared bound cut GCD CPU by 30.3% and the two GCD arms agreed on every frame's error indicator. The selective decoder used 44.8% less total CPU than shared-bound GCD while its 29-error advantage was inconclusive (458 vs 429 discordant frames, exact paired p=0.347). The shared-bound arm remained 64% slower than the small exhaustive multi-bit arm. Every output was parity-valid and every measured frame was under 500 µs.

Exhaustive objective controls covered 512 observations each on rate-one, SPC, length-eight generic and length-sixteen generic fixtures. The per-parent GCD run and the shared-bound run use the same observations. These arms implement soft-weight GCD for polar constituents. ORB-GCD with integer DAI remains a comparator for the standalone short-code decoder. [Shared-bound aggregate](shared.json) · [Initial per-parent aggregate](first-run/baseline.json) · [ORB-GCD](https://doi.org/10.1109/LWC.2025.3580156)
