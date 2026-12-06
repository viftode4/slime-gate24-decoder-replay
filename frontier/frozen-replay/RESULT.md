# GCD and ORBGRAND on the original capped OSD-3 audit observations

The replay regenerated the original b9b3f0e evaluator streams on vlad-kit and checked all eight ordered batch digests per family against Prior Runner's original 500 µs frame records. The matrix and seed-list digests match the original committed manifest. The same EPYC Rome host and GCC 13.3 compiled and timed all four arms. Calibration ran on disjoint development streams. Each panel uses 2,048 observations per family. [Protocol](README.md) · [Aggregate receipts and calibrations](evaluator-receipt)

Each entry gives frame errors and total process CPU in milliseconds. Capped OSD-3 and bounded OSD-2 use the original 500 µs outer deadline in all panels. The two added arms use different calibrated search cutoffs across panels.

| Code | Panel | Capped OSD-3 | Bounded OSD-2 | GCD | One-line ORBGRAND |
|---|---|---:|---:|---:|---:|
| BCH (127,64) | Matched | 242 / 79.993 | 281 / 84.676 | 467 / 79.642 | 1,308 / 79.686 |
| | Upper | 243 / 74.910 | 281 / 78.301 | 434 / 87.670 | 1,308 / 87.536 |
| | Full | 241 / 81.469 | 281 / 84.674 | 215 / 815.384 | 1,308 / 921.386 |
| CCSDS (128,64) | Matched | 255 / 76.476 | 282 / 82.028 | 471 / 77.604 | 1,343 / 78.389 |
| | Upper | 257 / 79.540 | 282 / 85.453 | 454 / 86.156 | 1,343 / 86.880 |
| | Full | 254 / 81.391 | 282 / 86.392 | 222 / 819.482 | 1,343 / 918.290 |

In the matched BCH panel, capped OSD-3 used 0.44% more CPU than GCD and 0.39% more than ORBGRAND. In the upper panel it used less CPU than both and had 243 versus 434 and 1,308 errors. In matched CCSDS, capped OSD-3 used 1.45% less CPU than GCD and 2.44% less than ORBGRAND. Against GCD in the matched panels, capped OSD-3 alone was correct on 229 BCH and 219 CCSDS frames. GCD alone was correct on four and three, respectively (exact two-sided p ≤ 5.5×10⁻⁶¹).

All 49,152 outputs passed parity validation. Every matched and upper output stayed within the 500 µs ceiling. GCD breached it once per code in the full panel, where it recovered more frames than capped OSD-3 at approximately ten times the aggregate CPU. The same-frame comparisons use in-tree implementations of GCD and ORBGRAND and include the parity-valid fallback for ORBGRAND abandonment. ORBGRAND's frame-error count stayed flat across the three timeouts.

In a separate public differential replay, the original and extended harnesses agreed on all 4,096 completed OSD-2 objectives. Capped objectives differed on nine BCH and five CCSDS public frames when timings changed, consistent with clock-limited triple search. The capped arm also varies slightly across panels on the original holdout. The private frame records stayed in the evaluator's directory. The remote replay staged the committed fixtures and seeds in an owner-only memory-backed directory and removed it on exit.
