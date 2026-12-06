# Gate-31 rescue on a wider SNR panel

The frozen gate-31 extension recovered 39 net frames on each code relative to gate 32. The compact bucket trimmed pooled p95 by 0.21 µs on BCH and 0.54 µs on CCSDS relative to the frozen extension. The rank-12 cap saved less than 0.5% CPU, added seven and nine frame errors, and raised the CCSDS maximum. Keep the frozen gate-31 extension as the reproduced candidate. The compact bucket is the implementation variant to check in a second timing run.

## Protocol

BCH(127,64) and CCSDS QC-LDPC(128,64), quantized BPSK AWGN, 4,096 frames per code per point at 0.5, 1, 1.5, 2, 2.5 and 3 dB Eb/N0. Each code uses eight freshly generated base seeds, with separate streams for each point and observations paired across all arms. The source manifest was hashed before the seed file was generated. These are development-owned seeds. Per-frame arm order rotates. GCC 13.3 with `-O3 -march=native`, sequential measurements on vlad-kit CPU 1. All arms use the same search deadlines. Every decoded word was parity-valid and every measured frame was below the 500 µs ceiling.

The frozen extension searches for order-three patterns that cancel the ten heaviest selected pivot coordinates when the incumbent LLR cost is in (31, 32]. The compact bucket uses a 64-bit candidate-rank mask and retains the full search in that band for these two codes. The rank-12 version restricts the lightest rank in each triple to the first twelve free coordinates. Above 32 all three gate-31 arms use the original projected triple search.

| Code | Arm | Frame errors | Information / codeword bit errors | CPU (ms) | p95 / p99 / max (µs) |
| --- | --- | ---: | ---: | ---: | ---: |
| BCH | Gate 32 | 2,814 | 41,985 / 83,432 | 577.73 | 40.844 / 62.477 / 145.799 |
| BCH | Frozen gate 31 | 2,775 | 41,424 / 82,342 | 579.07 | 41.181 / 62.580 / 129.882 |
| BCH | Compact gate 31 | 2,769 | 41,318 / 82,153 | 577.26 | 40.976 / 62.270 / 95.688 |
| BCH | Compact gate 31, rank 12 | 2,782 | 41,523 / 82,522 | 576.75 | 40.970 / 62.746 / 127.433 |
| CCSDS | Gate 32 | 2,930 | 41,699 / 84,026 | 532.58 | 40.212 / 61.339 / 130.939 |
| CCSDS | Frozen gate 31 | 2,891 | 41,166 / 82,980 | 535.12 | 40.640 / 61.399 / 131.073 |
| CCSDS | Compact gate 31 | 2,895 | 41,189 / 83,080 | 535.77 | 40.100 / 61.489 / 114.398 |
| CCSDS | Compact gate 31, rank 12 | 2,900 | 41,273 / 83,224 | 534.13 | 39.919 / 61.639 / 277.234 |

Frozen extension versus gate 32 had 47:8 and 46:7 discordant correct frames (exact two-sided McNemar p = 8.07e-8 and 4.00e-8). Compact versus frozen extension had 9:3 and 6:10 (p = 0.146 and 0.454). Rank 12 versus frozen extension had 8:15 and 8:17 (p = 0.210 and 0.108). Compact preserves the zero-bucket search in the absence of timing cutoffs. The full decoder still has clock-based pruning and the paired outcomes do vary. Pooled p95 gains were small and p95 moved in both directions across SNR points. The rank cap shows no dependable tail improvement.

## Replay receipts

- [Frozen source manifest](PROTOCOL.sha256), [seeds](seeds.json), [summary by point](receipt/result.json), [paired observations and timings](receipt/per-frame.jsonl.gz), and [worker log](offhost.log). Source and both receipt hashes were checked against the worker.
- The harness passed 256 exhaustive small-code controls. The separate [bucket control](bucket-control.cpp) tested the full and rank-12 compact searches against direct enumeration on 512 standard-code frames. All 1,024 comparisons agreed. The control also checked the legacy zero bucket and output parity and cost. [Control log](bucket-control.log).

## Same-observation timing replay

Every observation hash matched the first run. On BCH, p95 was 41.464 µs for frozen gate 31 and 41.286 µs for compact. On CCSDS, p95 was 39.278 and 39.037 µs. The compact arm's observed maximum was higher than the frozen extension on both codes in the repeat. The rank cap added 4 BCH and 13 CCSDS frame errors in the repeat. The frozen extension again recovered 39 net frames per code versus gate 32. The compact p95 effect held in direction at a sub-microsecond magnitude. The maximum-time effect varied across the two runs.

[Timing replay summary](timing-replay/result.json), SHA-256 `96a43771d4e8f91c0680f13397f8002fd293bd42835bbdc0ec240a3e437ed1ec`. In the native JSON summaries the field `candidate_only` refers to the projected reference arm because the shared aggregator calls it the candidate. The prose above gives the test arm first.
