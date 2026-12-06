# Rank-ordered GCD and expected-cost stopping

This comparison uses four arms on 4,096 paired BPSK/AWGN frames per code. The projected OSD and exact-weight adaptive GCD arms reuse the previous kernels. The two new arms order free-coordinate patterns by a one-line approximation to ordered reliability, score each candidate with the exact quantized channel objective and prune with an admissible free-coordinate cost bound. The stopping arm additionally compares the incumbent with the next approximate rank cost plus the channel-derived expected pivot cost. Its heuristic stop carries no optimality certificate. The vlad-kit build used GCC 13.3 and a pinned EPYC process core. Calibration and evaluation used separate recorded seeds.

| Code | Projected OSD FE / CPU | Exact-weight GCD FE / CPU | Rank-ordered GCD FE / CPU | Rank-ordered GCD with stop FE / CPU |
| --- | ---: | ---: | ---: | ---: |
| BCH (127,64), calibrated | 456 / 105.76 ms | 1,063 / 113.43 ms | 1,283 / 112.58 ms | 860 / 112.24 ms |
| CCSDS (128,64), calibrated | 459 / 101.43 ms | 1,095 / 102.42 ms | 1,371 / 102.35 ms | 927 / 105.96 ms |
| BCH (127,64), extended | 454 / 115.06 ms | 427 / 1,632.81 ms | 286 / 1,808.81 ms | 301 / 347.75 ms |
| CCSDS (128,64), extended | 459 / 111.49 ms | 436 / 1,656.44 ms | 294 / 1,809.69 ms | 310 / 348.24 ms |

In the calibrated panels, projected OSD used 1.0–6.8% less measured CPU than each comparator and made fewer frame errors. The stopping arm was the strongest comparator at this budget, with discordant wins of 406:2 and 471:3 in favor of projected OSD. At the extended budget, the stopping arm spent about three times the projected CPU and achieved fewer frame errors. Relative to the unstopped rank arm at the same extended ceiling, it used about 19% of CPU and added 15 BCH and 16 CCSDS frame errors.

All calibrated outputs passed parity and all stayed within the harness limits. The extended exact-weight arm recorded three time-limit breaches per code. All 256 small-code exhaustive controls passed, including objective checks for every claimed certificate. At a separate seed set and much larger work budget, the independent evaluator found strictly better valid words on 177 of 238 projected OSD errors. [Independent high-work audit](../ml-audit/RESULT.md)

The published ORB-GCD integer DAI equation is unavailable in the accessible primary record. The rank and stopping arms here implement the equations described above. An exact ORB-GCD comparison remains open. [Published ORB-GCD record](https://doi.org/10.1109/LWC.2025.3580156)

[Source manifest](receipt/manifest.json) · [Seeds](receipt/seeds.json) · [Worker log](offhost.log) · [Receipt hashes](SHA256SUMS)
