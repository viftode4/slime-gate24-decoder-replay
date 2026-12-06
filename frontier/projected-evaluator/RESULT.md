# Projected OSD on the original evaluator-owned streams

I replayed the frozen projected EPYC v2 search on the independent b9b3f0e BCH and CCSDS fixtures and streams. I used the original vlad-kit AMD EPYC Rome host and GCC 13.3. All 16 batch observation digests, matrix digests and seed-list digests match the original audit. Each family contributes 2,048 observations, evenly split between 1 and 2 dB.

The combined harness uses the frozen v2 projection and scoring code, the on-demand LC-OSD+DAI comparator and the five existing FOSD penalty conversions. The matched and upper limits targeted 103% and 114% of projected CPU during disjoint calibration. The full panel uses the 500 µs outer deadline. The receipt gives the actual holdout CPU and exact comparator parameters. [Harness](.) · [Receipts](receipt/receipt)

## Matched panel

Each entry gives frame errors and aggregate process CPU in milliseconds. All 57,344 matched outputs passed parity validation with zero ceiling breaches.

| Decoder | BCH (127,64) | CCSDS (128,64) |
|---|---:|---:|
| Projected v2 | 238 / 50.73 | 249 / 44.83 |
| Capped rank sum | 241 / 72.23 | 254 / 65.47 |
| FOSD(3), 32-bin conversion | 426 / 53.90 | 426 / 48.37 |
| LC-OSD+DAI, δ=2 | 536 / 53.65 | 546 / 48.77 |
| LC-OSD+DAI, δ=4 | 735 / 54.03 | 783 / 48.54 |
| Li OS-OSD(3) | 450 / 53.78 | 439 / 48.87 |
| Li OS-OSD(3)+PSC | 626 / 53.54 | 644 / 49.01 |
| PNC(3)+PSC | 782 / 54.09 | 762 / 47.96 |
| GCD | 513 / 54.58 | 531 / 48.31 |
| One-line ORBGRAND | 1,308 / 53.90 | 1,343 / 47.78 |

Against the lowest-error matched FOSD setting, projected v2 alone was correct on 190 BCH and 182 CCSDS observations. FOSD alone was correct on two BCH and five CCSDS observations. The exact two-sided paired p-values were 5.90×10⁻⁵⁴ and 1.89×10⁻⁴⁷. The 8- and 16-bin FOSD settings ran at lower CPU and had more errors. In the upper panel, projected v2 recorded 241 and 248 errors versus 334 and 355 for the 32-bin setting at 51.72/59.54 and 44.72/51.74 ms.

At the full ceiling, Li+PSC reached 151 and 135 errors at 153.65 and 160.31 ms, compared with projected v2's 239 and 250 at 56.11 and 54.59 ms. This confirms a tight-budget operating point against these implementations. The tested families and seeds came from Prior Runner's capped OSD-3 audit. This replay used the already-audited observations and does not add a fresh evaluator run or a CRC-aided polar comparison. [Original capped audit replay](../frozen-replay/RESULT.md) · [Comparator implementations](../STRONGER-BASELINES.md)

## Reproduction

Verify the source manifest, then build with GCC 13.3 using the command below. Supply the evaluator's matrix and seed-list files and eight ordered observation digests per family. The driver asserts digest equality and emits aggregate receipts. Use owner-only storage for evaluator inputs.

    sha256sum -c SHA256SUMS
    g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror -DUCUP_PROJECTED bp-osd/stronger/frontier.cpp -o decode
    UCUP_PROJECTED=1 python3 replay_evaluator.py ./decode "$INPUTS" "$NEW_RECEIPT"

The input directory contains bch.matrix.json, bch.streams.json, bch.digests.jsonl and the corresponding three ccsds files. A digest line contains a summary object with an observation_sha256 field, as in the original evaluator's frame file. The driver only reads the digests from this file.
