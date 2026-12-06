# ORBGRAND extensions on the frozen gate31 and UCI panels

The serial CPU implementations of partial elimination and generalized segmentation made more frame errors than the designated decoder on all four CPU-matched replays. The replays used the original evaluator observations and GCC 13.3 on SLIME, pinned to logical CPU 2 of the Intel Core i7-6700. The vlad-kit attempt failed its source-checkout check, then its disk threshold prevented resubmission. All four fixtures used local calibration and same-run controls. The UCI harness import collision was resolved before measuring any UCI frames.

Each table cell gives frame errors and aggregate CPU in milliseconds. There were 8,192 observations per algebraic fixture and 12,288 per UCI fixture. The BCH and CCSDS reference was extended zero with its frozen gate of 31. The UCI reference was the list-4 hybrid with its original rescue.

| Fixture | Reference | One-line ORB | Partial elimination | 4 segments, global | 8 segments, global | 8 segments, local |
|---|---:|---:|---:|---:|---:|---:|
| BCH (127,64) | 918 / 398.78 | 5,387 / 398.25 | 5,387 / 397.39 | 5,387 / 398.08 | 5,387 / 397.80 | 5,387 / 397.58 |
| CCSDS (128,64) | 1,007 / 399.39 | 5,397 / 400.41 | 5,397 / 397.91 | 5,397 / 396.63 | 5,397 / 398.87 | 5,397 / 397.90 |
| UCI repetition | 1,148 / 543.00 | 6,775 / 582.38 | 6,775 / 581.81 | 6,775 / 580.23 | 6,775 / 583.26 | 6,775 / 581.02 |
| UCI shortening | 1,174 / 618.83 | 6,072 / 671.07 | 6,072 / 671.58 | 6,072 / 669.84 | 6,072 / 672.33 | 6,072 / 672.45 |

The eight-segment arm used three parity constraints on BCH and four on CCSDS and both UCI fixtures. The 4-segment arm used one fewer on each. On the matched BCH run, the eight-segment global arm recorded about 131,000 full checks or initial checks, versus 2.0 million for one-line ORB. The per-frame correctness and channel objectives agreed on all 8,192 observations.

The 440 µs internal-cutoff panel gave the guessing decoders more aggregate CPU. The table gives partial elimination and the one-line ORB reference at this cutoff.

| Fixture | Reference | Partial elimination | One-line ORB |
|---|---:|---:|---:|
| BCH (127,64) | 915 / 414.11 | 5,371 / 3,628.72 | 5,387 / 3,713.87 |
| CCSDS (128,64) | 1,011 / 408.34 | 5,360 / 3,627.68 | 5,397 / 3,700.04 |
| UCI repetition | 1,148 / 551.82 | 6,744 / 5,419.36 | 6,775 / 5,560.62 |
| UCI shortening | 1,185 / 633.49 | 6,001 / 5,127.95 | 6,072 / 5,364.48 |

## UCI comparison with the same list-4 front end

| Fixture | Panel | Hybrid | List-4 then soft DAI | Hybrid-only correct | DAI-only correct | Exact paired p |
|---|---|---:|---:|---:|---:|---:|
| UCI repetition | matched | 1,148 / 543.00 | 1,316 / 543.07 | 188 | 20 | 2e-35 |
| UCI repetition | upper | 1,161 / 556.10 | 1,207 / 645.75 | 103 | 57 | 0.000344 |
| UCI repetition | full | 1,148 / 551.82 | 1,045 / 1,150.12 | 48 | 151 | 1.33e-13 |
| UCI shortening | matched | 1,174 / 618.83 | 1,257 / 589.10 | 132 | 49 | 5.47e-10 |
| UCI shortening | upper | 1,176 / 625.42 | 1,187 / 677.31 | 94 | 83 | 0.452 |
| UCI shortening | full | 1,185 / 633.49 | 1,102 / 941.30 | 68 | 151 | 2.06e-08 |

On UCI shortening, the standalone projected decoder used 508.66 ms and had 1,177 errors. The hybrid used 618.83 ms and had 1,174 errors (paired p = 0.736).

## UCI shortening calibrated to standalone projected decoding

The follow-up used the same frozen 12,288 observations and pinned CPU. It fitted new cutoffs on the disjoint development streams with standalone projected decoding as the CPU target and kept the hybrid in the arm rotation. Each entry gives frame errors and aggregate process CPU in milliseconds.

| Decoder | Matched | Upper |
|---|---:|---:|
| Standalone projected | 1,178 / 505.55 | 1,177 / 516.08 |
| Hybrid | 1,173 / 617.68 | 1,182 / 632.74 |
| GCD | 1,930 / 507.63 | 1,828 / 594.33 |
| Soft DAI | 1,440 / 494.87 | 1,312 / 564.86 |
| List-4 then soft DAI | 1,469 / 477.38 | 1,347 / 550.15 |
| One-line ORB | 6,072 / 503.10 | 6,072 / 575.25 |
| Partial elimination | 6,072 / 502.34 | 6,072 / 575.59 |
| 8 segments, global | 6,072 / 504.36 | 6,072 / 579.21 |

Standalone projected spent 18.2% less CPU than the hybrid in the matched panel with five more errors (15 projected-only correct, 20 hybrid-only correct, paired p = 0.500). Against soft DAI at matched CPU, the corresponding discordance was 295–33 (p = 9.46×10⁻⁵⁴). In the upper panel, soft DAI spent 9.5% more CPU than standalone projected and the discordance was 177–42 (p = 6.54×10⁻²¹). The sole matched deadline breach was 582 µs in AFF3CT list-32. The upper panel had zero breaches. [Calibration](results/shortened-projected/calibration.json) · [Matched](results/shortened-projected/matched/result.json) · [Upper](results/shortened-projected/upper/result.json)

Raw verification covered 589,824 parity-valid outputs and confirmed all three panels reproduced the 24 original observation hashes. During the 440 µs internal-cutoff panel, standalone projected spent 671.65 ms versus 505.55 ms in the matched panel. Its CPU increased sharply in several consecutive batches at the same SNR. The full panel had 5,545 deadline breaches across arms, including 66 for standalone projected. Its results describe that run under timing drift. [Full panel](results/shortened-projected/full/result.json) · [Verification](results/shortened-projected/verification.log)

The published ORB-GCD and ORB-LC-OSD integer DAI formula is still needed for those comparisons. The public author follow-up specifies a rank-ordered information-part search and gives a soft-weight DAI rule. [CityUHK paper record](https://scholars.cityu.edu.hk/en/publications/ordered-reliability-bits-guessing-codeword-decoding-of-short-code/) · [Author follow-up, §§ IV-B and V-C](https://arxiv.org/html/2511.12108v3)

Recomputing the transmitted words' quantized channel costs from the verified observation streams identified 404 of the 1,178 standalone projected errors where the transmitted word scored strictly better. Four tied and 770 had a cheaper decoded word, so the transmitted word on those 770 frames cannot win under the same channel objective. The 404 strict misses broke down as 298, 99 and 7 at 1, 2 and 3 dB. An independent binary elimination in the decoder's reliability order placed 5, 347, 45 and 7 of the strict misses at free-coordinate orders 1, 3, 4 and 5, respectively. Only 105 of the 347 triples had one-based rank sum at most 32. The hybrid, GCD and soft DAI outputs offered a strictly cheaper alternative on 22 of the 1,178 projected errors. The comparison uses the already viewed matched panel as a diagnostic. [Diagnostic code](shortening-reach.py) · [Diagnostic output](results/shortened-projected/reach.json)

Exhausting order zero, singles and pairs on the 347 triple misses located 338 at or below gate 32 with the recorded objective equal to the exact order-two minimum. The other nine entered the triple search and returned the same order-two objective. All 347 finished below the arm's 255 µs deadline. The nine eligible words would pass the triple search's admissible cost bounds, so their absence is attributable to the local 32 µs cap. The exact order-two costs put 344 misses above gate 16 and 122 above gate 24. [Diagnostic output](results/shortened-projected/reach.json)

## Soft LC-OSD on UCI shortening

The paired follow-up added the existing soft-weight LC-OSD implementation at two and four dependent coordinates. The exhaustive test used the UCI basis and cost code, with the DAI margin disabled. All 768 outputs equaled the exhaustive quantized channel optimum, including 384 on small shortened codes.

| Decoder | Matched errors / CPU ms | Upper errors / CPU ms |
|---|---:|---:|
| Standalone projected | 1,172 / 531.70 | 1,172 / 525.96 |
| LC-OSD, two constraints | 3,032 / 528.82 | 1,821 / 586.71 |
| LC-OSD, four constraints | 4,794 / 524.38 | 2,077 / 594.83 |
| Soft DAI GCD | 1,480 / 509.11 | 1,351 / 566.84 |
| Hybrid | 1,188 / 645.24 | 1,178 / 638.74 |

In the matched panel, projected alone was correct on 1,894 frames and LC-OSD with two constraints alone was correct on 34. Both LC-OSD arms stayed within 500 µs in the matched panel. The upper panel recorded one breach for the four-constraint arm. [Calibration](results/shortened-soft-lcosd/calibration.json) · [Matched](results/shortened-soft-lcosd/matched/result.json) · [Upper](results/shortened-soft-lcosd/upper/result.json)

At the 440 µs internal cutoff, LC-OSD with four constraints reached 1,025 errors in 987.10 ms, compared with standalone projected's 1,181 errors in 551.02 ms. The two arms recorded 29 and 14 deadline breaches, respectively. The four-constraint arm alone was correct on 249 frames and projected alone on 93 (paired p = 1.41×10⁻¹⁷). This improvement used 1.79 times the aggregate CPU. [Full panel](results/shortened-soft-lcosd/full/result.json) · [Verification](results/shortened-soft-lcosd/verification.log)

## Projected search ablation on UCI shortening

All arms replayed the same 12,288 observations. New arms changed the order-two dispatch gate from 32 to 16 or 24, or used gate 24 with a 16 µs local triple cap. The frozen projected arm uses a 32 µs local cap. The gate-24 arm with the 32 µs cap reached its 255 µs per-frame ceiling in calibration without reaching the target aggregate CPU, so both budget panels used the same cutoff for it. Each cell gives errors and aggregate process CPU in milliseconds.

| Decoder | Matched | Upper |
|---|---:|---:|
| Standalone projected, gate 32 | 1,170 / 496.79 | 1,171 / 513.59 |
| Gate 16 | 1,187 / 487.95 | 1,031 / 554.65 |
| Gate 24 | 1,090 / 450.43 | 1,091 / 462.17 |
| Gate 24, 16 µs cap | 1,180 / 440.54 | 1,191 / 449.98 |
| Soft LC-OSD, two constraints | 3,128 / 489.29 | 1,917 / 570.08 |
| Soft LC-OSD, four constraints | 4,461 / 499.56 | 2,718 / 558.34 |

Gate 24 with the original triple cap corrected 82 frames where standalone projected failed and lost two frames on the matched panel (exact paired p = 3.69×10⁻²²). The net error reductions were 38, 41 and one at 1, 2 and 3 dB. The upper panel showed 84 recoveries and four losses (p = 1.58×10⁻²⁰). The matched panel recorded zero 500 µs breaches across all arms. The upper panel recorded six among the other controls, and zero among the ablations, projected and LC-OSD. These are replays on an already viewed fixture, and the gate variants and original reference are separate compiled call sites. [Calibration](results/shortened-gates/calibration.json) · [Matched](results/shortened-gates/matched/result.json) · [Upper](results/shortened-gates/upper/result.json)

In the full panel, gate 16 reached 980 errors in 591.61 ms, gate 24 reached 1,089 in 471.97 ms and the reference reached 1,170 in 513.94 ms. All three kept the projected decoder's 255 µs outer deadline and recorded zero breaches. LC-OSD with four constraints reached 1,016 errors at 963.44 ms with 12 breaches. Raw verification covered 774,144 parity-valid outputs and confirmed the 24 original observation hashes in each panel. [Full panel](results/shortened-gates/full/result.json) · [Verification](results/shortened-gates/verification.log)

## Verification

The 974 exhaustive controls checked full parity and the minimum rank objective, using an independent local-rank score for the paper’s segment-local rule. The original segmented implementation could skip a rank bucket when a correction passed the projected syndrome and failed the full check. A regression case measured rank cost 10 against an exhaustive minimum of 6. The corrected search keeps later extensions of the branch.

The raw verification checked all 1,572,864 decoder outputs, observation hashes across the three panels, the saved cutoffs, and aggregate and per-SNR errors, CPU and tails. Every output had zero syndrome. Across all arms, the matched, upper and 440 µs panels had 0, 0 and 994 timings above 500 µs, respectively. The 440 µs panel had 338 breaches in the five ORB arms alone.

The segmented implementation uses the paper’s parity constraints and includes its segment-local rank objective. It uses deterministic balancing and a suffix dynamic program for serial enumeration. These timings apply to that implementation and the frozen replay fixtures. Exact integer ORB-GCD DAI, an external replay, publication or adoption, and the UCup ranking objective remain open. Submission 09 is the contest base. [Partial elimination](https://arxiv.org/html/2602.01174v1#S3) · [Generalized segmented GRAND](https://arxiv.org/html/2607.12147v1#S3)

See [replay instructions](README.md), [raw verification](results/verification.log) and the [36-file UCI replay](../uci-grand/uci-grand-replay.tar.gz). The archive was extracted separately and both included checksum manifests passed.


## Gate transfer to repetition, BCH and CCSDS

The gate ablation binary was rebuilt with gate 16 and gate 24 arms in both the UCI and gate31 harnesses. The UCI gates were chosen on the shortening fixture. Each arm is calibrated to standalone projected decoding on disjoint development streams. The frozen evaluator observation hashes were replayed, and the harness validated every output. These are transfers to fixtures the gates were not tuned on, but the observation streams were already viewed. Cells give errors and aggregate process CPU in milliseconds. [Receipts](results/GATES-TRANSFER.sha256)

| Fixture | Panel | Projected | Gate 16 | Gate 24 |
|---|---|---:|---:|---:|
| Repetition | Matched | 1,156 / 611.1 | 1,299 / 614.4 | 938 / 596.6 |
| | Upper | 1,156 / 629.4 | 1,089 / 726.6 | 943 / 615.4 |
| | Full | 1,157 / 615.7 | 912 / 793.3 | 928 / 615.4 |
| BCH (127,64) | Matched | 942 / 398.8 | 1,114 / 401.7 | 1,079 / 398.3 |
| | Upper | 939 / 401.1 | 1,067 / 454.3 | 716 / 442.9 |
| | Full | 938 / 408.3 | 711 / 595.1 | 714 / 458.5 |
| CCSDS (128,64) | Matched | 1,022 / 403.7 | 1,197 / 396.8 | 1,156 / 401.7 |
| | Upper | 1,019 / 400.3 | 1,142 / 450.1 | 806 / 445.7 |
| | Full | 1,017 / 404.6 | 803 / 600.8 | 798 / 458.5 |

Gate 24 transfers on repetition with fewer errors and less CPU than projected in every panel. On BCH and CCSDS it loses at matched CPU, because the calibrated cutoff starves its larger search. With 10–12% more CPU it cuts errors by 24% on BCH and 21% on CCSDS. Gate 16 needs about 45–50% more CPU for similar full-panel errors. Standalone projected cannot use the extra time, as it keeps its 255 µs deadline. No gate is better on all three codes at equal CPU. Independently drawn seeds, paired tests and an equal-CPU comparison against GCD and OSD at this larger budget remain open.

## Fresh-seed gate 24 transfer (5 Dec)

`benchmark.py --projected-ablation --fresh-seed 20261205` draws new evaluator seeds (calibration seeds unchanged, hashes recorded in `fresh-observations.json`) so no stream was previously viewed. Same binary and calibration procedure as above. Errors / CPU ms, single core, host heavily loaded (load ~50 on 8 cores, so absolute CPU is noisy; arms alternate per frame). [Receipts](results/gates-fresh)

| Fixture | Panel | Projected | Zero | Gate 24 | Gate 24 vs projected (recoveries–losses) |
|---|---|---:|---:|---:|---|
| BCH | Matched | 946/390 | 861/405 | 1,072/388 | 2–128 |
| | Upper | 946/394 | 861/409 | 752/436 | 210–16 |
| | Full | 944/398 | 861/410 | 745/448 | 215–16 |
| CCSDS | Matched | 971/385 | 932/391 | 1,083/387 | 0–112 |
| | Upper | 968/378 | 932/384 | 743/424 | 238–13 |
| | Full | 964/387 | 932/389 | 739/440 | 239–14 |
| Repetition | Matched | 1,109/632 | | 916/611 | 206–13 |
| | Upper | 1,106/616 | | 899/601 | 218–11 |

The earlier pattern replicates on fresh seeds: gate 24 wins on repetition at equal CPU, and loses on BCH and CCSDS at matched CPU (p < 1e-33), but with +8–12% CPU it recovers 210–238 frames against 13–16 losses (p < 1e-43), also against the `zero` arm (p < 1e-23). The ORB-family arms (orbgrand, partial, segmented) fail the 500 µs ceiling at these cutoffs and are not competitive. Calibrated gate 24 cutoff is 58 µs on BCH versus 99 µs in the upper panel: the matched budget cuts off the triple search before it completes. Still open: GCD/ORB-GCD/OSD at the upper budget on BCH/CCSDS, and an outside replay.

Indirect GCD/OSD context (not a same-harness comparison). In the separate [GCD-fixed replay](../../gcd-fixed/RESULT.md), at 114% of projected CPU the reliability-adaptive GCD made 1,018 (BCH) and 1,109 (CCSDS) errors per 4,096 frames against 453 and 484 for projected, and fixed systematic GCD made about 3,980–4,000. That harness gives GCD a 14% CPU premium and it still makes about 2.2× projected's errors; gate 24 at +8–12% above projected cut errors by 20–25% below projected in the fresh panel above. Different seeds, frames per panel and host, so this orders the decoders but is not a paired test. A same-harness GCD/ORB-GCD/OSD arm at the gate 24 upper budget is still open (needs the gate24 search in the `ranked-gcd` evaluator or GCD in the UCI binary).
