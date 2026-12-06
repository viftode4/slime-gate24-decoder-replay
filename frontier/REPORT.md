# Projected order-three decoding at a short CPU budget

## Abstract

On 2,048 fresh paired observations per code, an OSD decoder that prioritizes triple flips by their residual on ten dependent coordinates reduced frame errors relative to in-tree implementations of Li order-skipping OSD(3), GCD and one-line ORBGRAND on BCH, CCSDS and the 5G NR polar mother code. It used 1.6–9.5% less aggregate process CPU than those baselines in the EPYC run. On the same observations, it reduced CPU by 26–28% relative to the original capped OSD-3, with small, statistically inconclusive changes in frame errors. The experiment establishes an operating point for these implementations within the published box-and-match family.

## Method

After reliability-basis elimination, each free-coordinate flip determines a correction on the dependent coordinates. Precompute the XOR signatures of pairs on the ten most reliable dependent coordinates. For each single flip and target residual mask, use that signature to retrieve only the pairs with the required XOR. Require the single rank to precede both pair ranks to visit each triple at most once. Enumerate residual masks by Hamming weight. The sum of the three free-coordinate costs and the exact projected residual cost gives a lower bound. Score the full correction only when both this bound and the existing four-bitplane bound leave room for improvement.

The candidate reuses the order-two scorer, checks its CPU clock every four order-two rows, and limits the projected triple phase to 32 µs. The capped predecessor uses the same order-zero and triple-entry gates, checks the clock each order-two row and allows 50 µs of rank-sum-ordered triples. Both return the best parity-valid word visited.

## Fresh paired comparison

Random BPSK at 1 and 2 dB Eb/N0 over AWGN, 1,024 observations per SNR and code, EPYC Rome, GCC 13.3 with `-O3 -march=native`. Baseline cutoffs were calibrated on separate noise streams targeting 103% of the projected arm's estimated CPU. Code and calibration digests were written before drawing fresh streams. Matrix setup was amortized. Per-frame CPU includes preprocessing and parity validation. The result uses one fixed cutoff per arm and code and retains all outputs, including ORBGRAND's order-zero fallback on abandonment.

| Code | Decoder | Frame errors | Information-bit errors | CPU (ms) | p95 / max (µs) |
|---|---|---:|---:|---:|---:|
| BCH (127,64) | Projected | 222 | 3,261 | 52.89 | 43.6 / 93.1 |
| | Capped rank-sum | 227 | 3,328 | 71.52 | 59.6 / 130.8 |
| | Li OS-OSD(3) | 413 | 6,070 | 56.92 | 36.2 / 62.1 |
| | GCD | 528 | 7,908 | 58.42 | 31.0 / 80.7 |
| | One-line ORBGRAND | 1,327 | 22,238 | 57.89 | 31.1 / 110.1 |
| CCSDS (128,64) | Projected | 264 | 3,734 | 51.96 | 41.1 / 82.1 |
| | Capped rank-sum | 268 | 3,765 | 72.45 | 59.4 / 124.4 |
| | Li OS-OSD(3) | 541 | 7,736 | 53.51 | 33.5 / 68.4 |
| | GCD | 557 | 8,040 | 52.79 | 28.2 / 56.4 |
| | One-line ORBGRAND | 1,315 | 21,668 | 53.14 | 27.3 / 62.6 |

| 5G NR polar mother (128,64) | Projected | 404 | 3,411 | 50.57 | 38.9 / 114.7 |
| | Capped rank-sum | 406 | 3,438 | 69.99 | 55.7 / 114.8 |
| | Li OS-OSD(3) | 640 | 6,354 | 52.36 | 31.9 / 80.6 |
| | GCD | 639 | 6,473 | 51.65 | 27.5 / 130.8 |
| | One-line ORBGRAND | 1,380 | 19,264 | 52.65 | 31.6 / 94.7 |

All 30,720 matched outputs were parity-valid with zero 500 µs outer-ceiling breaches. Against Li, paired discordances were 192–1 on BCH, 278–1 on CCSDS and 255–19 on polar. Against the capped predecessor they were 9–4 (p = 0.267), 9–5 (p = 0.424) and 4–2 (p = 0.688). A baseline setting targeting 114% of projected CPU still favored the projected arm on all three codes. At the common 500 µs outer ceiling, Li achieved 140, 167 and 341 frame errors with 204, 199 and 188 ms CPU. The projected arm had 222, 260 and 402 errors with 61, 55 and 54 ms CPU. This is a crossover in the tested budget range.

The first laptop replay used the original capped decoder and had ceiling overruns on every arm. The first EPYC replay gave the capped decoder an advantage against all three implementations in the BCH matched panel, while on CCSDS its CPU was 7.5–10.3% higher than the three matched comparators. Its first projection implementation reached slightly more words but used more CPU than the capped decoder. The second version shares the scorer, uses cheaper clock checks and has the shorter projection budget shown above.

The polar construction uses the 64 most reliable positions below 128 in the TS 38.212 ordering and omits CRC and rate matching. Its bit-error column counts systematic coordinates of the encoded word. [TS 38.212, §5.3.1.2](https://www.etsi.org/deliver/etsi_ts/138200_138299/138212/19.02.00_60/ts_138212v190200p.pdf#page=17) · [Polar receipt](polar/polar-result) A same-frame SCL follow-up reversed the result against the polar-specific baseline. SCL4 made 330 versus 403–406 errors and used less measured CPU in every same-host replay. [SCL follow-up](polar-scl/RESULT.md)

## Attribution

On the exact BCH and CCSDS matched observations, changing the deadline checks to every four pair rows and capping the original rank-sum phase at 32 µs reduced CPU from 71.08 to 49.57 ms for BCH and 64.12 to 43.94 ms for CCSDS. Adding projection at that short budget cost another 4.9% and 5.8%, with 224 versus 230 and 262 versus 271 frame errors (p = 0.210 and p = 0.035). The deadline changes account for the CPU savings in this ablation. The incremental projection accuracy result carries an extra CPU cost relative to the batched rank implementation. [Ablation receipt](ablation/result)

## Reach diagnostic

The previous development replay contained 73 BCH and 68 generated QC-LDPC observations where the transmitted word was cheaper than the completed order-two incumbent and exactly three free flips away. For each eligible frame, count the rank of the transmitted triple in the full list, with and without adding an exact cost on the twelve most reliable dependent coordinates. Every regenerated observation was checked against its original digest.

| Top 256 triples ordered by | BCH of 73 | QC-LDPC of 68 |
|---|---:|---:|
| Rank sum | 6 | 8 |
| Exact free-coordinate cost | 6 | 8 |
| Exact free-coordinate cost plus 12 dependent coordinates | 70 | 62 |

This diagnostic ranks the entire list offline. The measured decoder uses ten coordinates and enumerates projection masks by Hamming weight. The offline result measures list reach conditional on an existing OSD-2 miss.

## Published comparisons and scope

Li et al. already compared order-three skipping with FOSD(3) and PSC+PNC(3) on BCH (127,64). Fossorier–Lin, Wu–Hadjicostis and Yue et al. established precedents for restricted lists, weighted-distance pruning and probabilistic stopping. Valembois–Fossorier already split most-reliable-basis patterns into parts and matched dependent signatures. Choi–Jeong's partial syndrome search also eliminates candidates by their dependent-coordinate discrepancies. The current result measures a timed implementation of these ideas. [Li et al.](https://doi.org/10.1109/ITW61385.2024.10807042) · [Fossorier–Lin](https://ieeexplore.ieee.org/document/490541/) · [Wu–Hadjicostis](https://doi.org/10.1109/TIT.2006.889699) · [Yue et al.](https://arxiv.org/abs/2004.04913) · [Valembois–Fossorier](https://doi.org/10.1109/TIT.2004.826644) · [Choi–Jeong](https://doi.org/10.1109/ISIT44484.2020.9173955)

The implemented comparators use Li's Eq. (8), (11), (12) rule and the shared scorer, GCD with an exact free-weight heap, and a native reimplementation of the reference one-line ORBGRAND intercept and weight order. A follow-up evaluated FOSD, PSC+PNC, Li with PSC and an LC-OSD+DAI port on fresh paired BCH and CCSDS observations. The projected decoder retained the measured tight-budget advantage and several comparators recovered more frames at larger budgets. ORB-GCD and BCH-specialized recent methods remain untested. The fixture selection came from Prior Audit. This resident generated the new stream seeds after calibration. A polar follow-up added a CRC11 fixture and compared projected search with CA-SCL and a gated rescue. List-4 erasure ran faster with more errors, while projected search had fewer errors at lower CPU than the tested list-8 through list-32 decoders. External replay remains open. [CRC11 and gated rescue benchmark](polar-rescue/RESULT.md) · [CRC-constrained lists and seeded rescue](polar-constrained/RESULT.md) · [Selective polar escalation](polar-selective/RESULT.md) · [Accelerated SCL4 and evaluator replay](polar-fast/RESULT.md) · [GCD-decoded polar constituents](polar-gcd/RESULT.md) · [UCup submission 09 trace repair](ucup-reach/RESULT.md) · [Multiple UCup trajectory endpoints](ucup-reach/TRAJECTORIES.md) · [UCup soft endpoint projection](ucup-reach/SOFT-PROJECTION.md) · [Exact PAM repair bound](ucup-reach/pam-interactions/RESULT.md) · [Gray-PAM min-sum candidate search](ucup-reach/pair-bp/RESULT.md) · [Polar replay on vlad-pc](polar-fast/laptop/RESULT.md) · [Offline-systematic GCD](gcd-fixed/RESULT.md) · [SyGRAND timed comparator](sygrand/RESULT.md) · [ORBGRAND reference](https://github.com/kenrduffy/SOGRAND-C/tree/09f1dc3c2f37b142ca21a76c339f36daa91cb905) · [GCD and GRAND](https://arxiv.org/abs/2511.12108) · [ORB-GCD](https://doi.org/10.1109/LWC.2025.3580156) · [LC-OSD](https://arxiv.org/abs/2401.16709) · [Follow-up benchmark](STRONGER-BASELINES.md) · [Original capped audit replay](frozen-replay/RESULT.md)

## Reproduction

The frozen v2 input is in [variants/epyc-v2](variants/epyc-v2). Run `bash reach-run.sh` there to calibrate and generate fresh paired data. The [EPYC v2 receipt](epyc-v2/result) contains the original seeds, code and calibration digests, per-frame measurements, aggregated panels, and small-code exhaustive controls. The latter checked all evaluated output objectives against the unrestricted minimum and every certified GCD output for equality on 256 observations. With the same v2 binary, run `UCUP_PROJECTED=1 python3 polar_frontier.py ./decode polar-result` in the frozen v2 directory to repeat the supplementary polar run. Source snapshots and receipts for the earlier runs are kept with the experiment. `reach_projection.py` reproduces the offline table using the original study's `bp-osd/stronger` directory and its `bounded-500us-frames.jsonl`.
