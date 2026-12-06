# UCI hybrid against matched GCD and ORBGRAND

Two independently seed-drawn panels contain 12,288 paired frames each, split evenly across payload Eb/N0 of 1, 2 and 3 dB. The rate-matched polar fixtures use A=64, K=75 and N=128, with E=144 for repetition and E=112 for shortening. Every supplied and decoded word passed its fixture parity checks. All 476 small-code controls passed exhaustive soft-objective tests for exact GCD, one-line objective tests for ORBGRAND and output-validity tests for soft DAI. The measurements used pinned vlad-kit CPU 1 and GCC 13.3. [Protocol and independent replay](README.md) · [Worker log](worker.log)

## Closest measured points

| Fixture | Decoder | Frame errors | Payload bit errors | CPU (ms) | p95 (µs) | Max (µs) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Repetition | CRC-erasure hybrid | 1,038 | 30,811 | 267.49 | 62.99 | 198.04 |
| Repetition | GCD | 2,641 | 78,863 | 299.64 | 26.98 | 137.01 |
| Repetition | Soft GCD with DAI | 1,893 | 56,208 | 295.30 | 47.84 | 122.89 |
| Repetition | One-line ORBGRAND | 6,775 | 210,494 | 322.70 | 28.43 | 92.46 |
| Repetition | CRC-SCL4 then soft GCD with DAI | 1,384 | 41,111 | 285.91 | 67.72 | 177.22 |
| Repetition | Projected OSD | 1,138 | 33,849 | 323.62 | 43.70 | 132.56 |
| Repetition | Adaptive AFF3CT | 1,598 | 49,836 | 437.71 | 136.57 | 287.79 |
| Shortening | CRC-erasure hybrid | 1,159 | 30,936 | 311.12 | 66.54 | 120.21 |
| Shortening | GCD | 1,958 | 51,945 | 327.00 | 31.60 | 109.07 |
| Shortening | Soft GCD with DAI | 1,409 | 37,292 | 307.37 | 67.58 | 108.10 |
| Shortening | One-line ORBGRAND | 6,072 | 172,497 | 318.83 | 28.57 | 66.04 |
| Shortening | CRC-SCL4 then soft GCD with DAI | 1,403 | 37,351 | 302.59 | 67.41 | 94.04 |
| Shortening | Projected OSD | 1,173 | 31,266 | 282.07 | 39.14 | 84.07 |
| Shortening | Adaptive AFF3CT | 2,126 | 60,675 | 582.93 | 165.19 | 276.23 |

Every arm stayed below 500 µs at the matched and upper settings. In repetition the hybrid used less aggregate CPU than all four guessing comparators. It beat CRC-SCL4 then soft DAI by 361:15 on discordant correct frames (exact two-sided p=3.32×10⁻⁸⁷). The same comparison on shortening was 281:37 (p=1.38×10⁻⁴⁷) with 2.8% higher hybrid CPU. The upper shortening point resolves the CPU gap against both DAI controls. The hybrid records 1,157 errors at 314.62 ms. CRC-SCL4 then DAI has 1,238 errors at 374.36 ms, with a paired difference of 124:43 (p=2.67×10⁻¹⁰). Soft GCD with DAI has 1,248 errors at 376.00 ms.

Projected OSD takes 9.3% less CPU on shortening at the matched point, with 14 more frame errors and lower p95. The paired difference is 20:6 (p=.00936). The four guessing comparators on repetition and the upper settings on shortening use measured CPU at or above the hybrid. This brackets the competitive operating points without equating their cutoff values.

## Larger guessing budget

At 440 µs, CRC-SCL4 then DAI improves to 941 errors in repetition and 1,052 in shortening. It uses 934.42 and 687.05 ms, versus the hybrid's 284.66 and 320.51 ms in the same panels. Exact-weight GCD has the fewest tested errors in shortening at 1,014, with 2,986.70 ms. Across the four guessing arms the 440 µs search cutoff incurred 978 measured breaches above 500 µs in repetition and 430 in shortening. The hybrid had zero in both. The main timing excludes the post-decode independent parity check consistently. ORBGRAND outputs had the same error indicator and objective at both limits on every repetition frame and all but one shortened frame. This result is for the in-tree one-line search with a parity-valid fallback. Multi-line and syndrome-segmented GRAND, ORB-GCD's published integer DAI and outside lab verification remain open.

[Repetition matched](repetition-matched/result.json) · [Repetition upper](repetition-upper/result.json) · [Repetition full](repetition-full/result.json) · [Shortening matched](shortened-matched/result.json) · [Shortening upper](shortened-upper/result.json) · [Shortening full](shortened-full/result.json). Output hashes, observation digests, validity, paired discordances and timing tails were checked from the downloaded per-frame receipts. For very small p-values the stored floating-point value can underflow to zero. The paired counts remain exact.

## Clean archive replay

The source-only archive was extracted into a fresh vlad-kit directory and its `replay.sh` rebuilt both executables, reran the 476 controls and completed all six panels. All observation hashes and selected cutoffs matched. Repetition matched gave 1,042 hybrid errors at 260.43 ms versus 1,367 at 282.61 ms for CRC-SCL4 with DAI rescue. Shortening upper gave 1,156 hybrid errors at 316.17 ms versus 1,227 at 375.64 ms for that control. Neither matched nor upper archive panel had a deadline breach. [Source-only archive](uci-grand-replay.tar.gz) · [Clean archive log](archive-replay/replay.log)
