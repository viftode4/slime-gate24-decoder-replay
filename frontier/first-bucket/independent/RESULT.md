# Independent replay of frozen first-bucket gates

Ran the previously calibrated gates for projected, zero and extended zero in that order. BCH used 32, 27, 31 and CCSDS used 32, 29, 31. The source, gates and 16 independently drawn 96-bit seeds were frozen in `PROTOCOL.sha256` before replay. Each code has 4,096 paired observations at each of 1 and 2 dB, for 8,192 per code. The run used CPU 0 on vlad-kit (AMD EPYC Rome, GCC 13.3). The executable SHA-256 matched the earlier compiled binary.

| Code | Decoder | Frame errors | Information-bit errors | Codeword-bit errors | Total CPU (ms) | p95 (µs) | Max (µs) |
|---|---|---:|---:|---:|---:|---:|---:|
| BCH(127,64) | Projected | 904 | 13,428 | 26,279 | 206.987 | 43.891 | 118.603 |
| BCH(127,64) | Zero | 827 | 12,308 | 24,084 | 208.663 | 42.839 | 118.630 |
| BCH(127,64) | Extended zero | 877 | 13,016 | 25,529 | 207.783 | 44.483 | 110.004 |
| CCSDS(128,64) | Projected | 995 | 13,750 | 28,072 | 200.741 | 42.644 | 101.035 |
| CCSDS(128,64) | Zero | 980 | 13,564 | 27,668 | 200.475 | 40.992 | 127.064 |
| CCSDS(128,64) | Extended zero | 982 | 13,563 | 27,700 | 201.354 | 44.620 | 106.827 |

The paired counts give the number correct only with the named decoder and the number correct only with projected. The p-values are exact, two-sided.

| Code | Decoder | Paired counts | p | CPU difference |
|---|---|---:|---:|---:|
| BCH | Zero | 140 vs 63 | 6.76e-8 | +0.81% |
| BCH | Extended zero | 34 vs 7 | 2.53e-5 | +0.38% |
| CCSDS | Zero | 69 vs 54 | 0.207 | −0.13% |
| CCSDS | Extended zero | 17 vs 4 | 0.00720 | +0.31% |

| Code | SNR (dB) | Projected FE | Zero FE | Extended zero FE |
|---|---:|---:|---:|---:|
| BCH | 1 | 814 | 728 | 799 |
| BCH | 2 | 90 | 99 | 78 |
| CCSDS | 1 | 884 | 850 | 874 |
| CCSDS | 2 | 111 | 130 | 108 |

Extended zero had fewer frame errors in all four code/SNR cells with 0.31–0.38% higher total CPU and higher p95 on both codes. Zero gained at 1 dB and lost at 2 dB on both codes. Its 2 dB CCSDS loss was 11 zero-only successes to 30 projected-only successes (p = 0.00432). The only measured CPU reduction was for zero on CCSDS, where the overall frame-error difference was statistically unresolved. All 49,152 outputs passed the parity check. No measured frame exceeded 255 µs or the 500 µs outer ceiling.

`result.json` contains per-SNR CPU, tail, paired and bit-error statistics. `per-frame.jsonl.gz` contains the frame metrics and `offhost.log` records the successful run and SHA-256 digests. Both returned files matched the remote digests. A separate regeneration reproduced all 32 batch digests and verified 8,192 distinct quantized observation vectors per code. See `verification.log`.
