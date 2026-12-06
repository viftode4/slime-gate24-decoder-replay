# Additional published baselines at a short CPU budget

On fresh paired BCH and CCSDS observations, the projected order-three decoder made fewer frame errors than the best FOSD setting and the LC-OSD port at lower aggregate CPU. Several comparators recovered more frames when allowed more CPU. The matched panels put the projected decoder at roughly 22–25 µs of measured process CPU per frame, averaged across 1 and 2 dB.

## Protocol

Each matched panel uses 2,048 paired observations per code, split equally between 1 and 2 dB Eb/N0 for random BPSK over AWGN. The runs used the same vlad-kit AMD EPYC Rome host and GCC 13.3 with native optimization. The reported process CPU includes per-frame preprocessing, decoding and parity validation. Each code and arm uses a fixed timeout calibrated on separate development observations to target 103% of the projected arm's estimated CPU. The upper panel targets 114%. The full panel uses a common 500 µs outer deadline. The three panels within each run replay the same observations. Across runs, observation streams are fresh. Each manifest binds source and calibration before the evaluator draws its seeds. I checked the recorded hashes and batch observation digests.

## Matched panels

Each cell gives frame errors and total CPU in milliseconds. Each pair of code columns is from one run. All matched outputs in these two runs were parity-valid with zero 500 µs breaches.

| Comparator | BCH (127,64), LC run | CCSDS (128,64), LC run | BCH (127,64), skipping run | CCSDS (128,64), skipping run |
|---|---:|---:|---:|---:|
| Projected order three | 237 / 48.26 | 225 / 49.92 | 246 / 50.87 | 242 / 45.43 |
| LC-OSD+DAI, δ=2 | 522 / 53.82 | 590 / 51.75 | | |
| LC-OSD+DAI, δ=4 | 647 / 55.46 | 860 / 50.75 | | |
| FOSD(3), 32-bin calibration | | | 437 / 55.56 | 417 / 49.63 |
| Li OS-OSD(3)+PSC | | | 647 / 56.61 | 647 / 50.36 |
| PNC(3)+PSC | | | 772 / 56.23 | 786 / 48.76 |

Against FOSD at 32 bins per received-symbol amplitude, the projected decoder alone was correct on 195 BCH frames and 180 CCSDS frames. FOSD alone was correct on four and five frames (exact paired two-sided p ≤ 7.2×10⁻⁴⁷). The corresponding LC-OSD δ=2 discordances were 286–1 and 366–1 (p ≤ 2.4×10⁻⁸⁴). The projected decoder also had fewer errors against these comparators in the upper panels.

Under the common 500 µs outer deadline, FOSD at 64 bins had 159 and 174 frame errors at 197.41 and 181.11 ms. The projected arm had 248 and 243 at 56.76 and 52.66 ms on those observations. Li+PSC reached 161 and 173 at 165.18 and 155.24 ms. On the LC observations, LC-OSD δ=4 reached 179 and 162 errors at 198.02 and 195.12 ms, with 12 ceiling breaches on each code. The projected arm had 237 and 225 at 57.21 and 56.18 ms, with zero breaches.

## Comparator implementations

- **LC-OSD+DAI.** The independent C++ port follows Liang and Ma's projected-metric trellis search with the two or four most reliable dependent coordinates retained. It enumerates trellis paths by sidetracks from optimal suffixes and constructs continuation heaps on demand. It scores the full correction and applies the discrepancy estimate in Eq. (55). With DAI disabled, all 768 certified outputs on the small-code control matched the exhaustive ML objective. The initial port built all continuation heaps eagerly. Its separate paired result is retained in the receipt. [Liang and Ma](https://arxiv.org/abs/2401.16709)
- **FOSD and PNC+PSC.** The port uses Choi and Jeong's Algorithm 1 with the published BCH Hamming thresholds of 10 for immediate acceptance and 25 for weighted scoring, including on CCSDS. The FOSD penalty is 4.3 per dependent coordinate in the paper's seven-bit units. The paper does not specify the conversion from received-symbol amplitude to those units. I preserved the high-resolution decoder metric and swept five penalty conversions from 8 to 128 bins per amplitude unit. The 32-bin setting had the fewest frame errors at the matched timeouts on both streams. The 8- and 16-bin settings stopped early and used less measured CPU while recording more errors. PNC+PSC uses the zero-penalty bound. [Choi and Jeong](https://doi.org/10.1109/LCOMM.2019.2927218)
- **Li+PSC.** The port combines Li's reliability-based order threshold with the published Hamming stopping and scoring rules. The first benchmark included Li's order threshold alone. [Li et al.](https://doi.org/10.1109/ITW61385.2024.10807042)

These are in-tree implementations. Results depend on the timeout, cost representation and port. Modern BCH-specialized methods, ORB-GCD and an external implementation replay remain open. The ten-coordinate projection uses published matching ideas and the earlier ablation quantifies its incremental effect. [Main study](REPORT.md)

## Evaluator-owned replay

The combined harness also reproduced all 16 observation digests in Prior Runner’s original holdout on the original EPYC host. The projected v2 result retained its tight-budget advantage against the combined baseline roster. [Evaluator-owned replay](projected-evaluator/RESULT.md)

## Replay

Run the reach-run.sh script in the relevant source snapshot to compile, calibrate and generate fresh paired data. The receipt directories contain the frozen calibrations, manifest, seeds, small-code controls and frame-level results. The eager and initial skipping runs consumed different seeds from the primary panels above. [On-demand LC-OSD](lcosd-lazy) · [Initial LC-OSD](lcosd) · [Five-setting skipping sweep](skipping-tuned) · [Initial skipping run](skipping)

The standalone LC exact control is in [exact_lc.cpp](lcosd-lazy/bp-osd/stronger/exact_lc.cpp). In a temporary copy of that snapshot, disable the two DAI heuristic returns in the header, then compile the control with the same C++17 and native optimization flags and run it. This keeps the frozen timed source intact.
