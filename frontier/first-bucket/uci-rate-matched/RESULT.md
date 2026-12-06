# Rate-matched 5G NR UCI decoder replay

The fixture uses 64 payload bits, CRC11, 75 information bits, a 128-bit polar mother code and 144 transmitted bits. It exercises repetition, with 16 mother coordinates transmitted twice. It uses both the sub-block and triangular coded-bit interleavers. The AWGN simulation sums the unquantized observations from each repeated coordinate before quantization. Decoder time starts with the shared deinterleaved mother LLRs. The simulation tests the coding chain and excludes the PUCCH resource grid and receiver front end. [3GPP TS 38.212 V16.11.0, §§5.1, 5.3.1, 5.4.1 and 6.3.1](https://www.etsi.org/deliver/etsi_ts/138200_138299/138212/16.11.00_60/ts_138212v161100p.pdf)

The source table's 1,024 rank-value pairs parsed as complete permutations. Filtering the 128-entry fragment to 64 entries reproduced the prior UCI fixture's table. The separate [srsRAN encoder check](check-srsran.sh) used [srsRAN 4G at 9d2aac7](https://github.com/srsran/srsRAN_4G/tree/9d2aac7dcbc65f3bce8b9f1dd77a6fe631fd477a). The library independently generated the allocation, CRC, mother word and transmitted sequence. Both mother and transmitted words agreed exactly for the all-zero payload, all 64 single-bit payloads, and 256 random payloads. [Check log](srsran-check.log)

## Development comparison

The original local decoders ran on vlad-kit CPU 1 on 12,288 distinct, paired AWGN frames, 4,096 each at 1, 2 and 3 dB of payload Eb/N0. Eight development seeds were drawn after freezing the source. The run passed 512 exhaustive small-code controls. No arm exceeded 500 µs. Erasures count as frame errors. The bit counts below describe returned words.

| Decoder | Frame errors | Erasures | Payload bit errors | CPU (ms) | p95 (µs) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Local accelerated CRC-SCL4 with OSD0 fallback | 3,062 | 0 | 94,967 | 251.83 | 36.255 |
| Local accelerated CRC-SCL8 with OSD0 fallback | 2,453 | 0 | 76,060 | 550.61 | 67.529 |
| Local dynamic CRC-SCL4 | 3,445 | 0 | 87,684 | 399.59 | 44.769 |
| Projected OSD | 1,101 | 0 | 32,916 | 391.79 | 50.715 |
| Dynamic SCL2-seeded projected rescue | 1,056 | 0 | 31,639 | 396.08 | 65.929 |

Rescue beat unseeded projected OSD 58:13 on discordant correct frames (exact two-sided p=6.27e-8), for 1.1% more total CPU and 30% higher p95. This panel suggests a tradeoff between average CPU, latency and search coverage. It uses the project-local SCL implementation.

[Source manifest](PROTOCOL.sha256), [worker log](worker.log), [aggregate receipts](receipt/result.json), [paired per-frame receipts](receipt/per-frame.jsonl.gz).

## Paired AFF3CT comparison on evaluator-owned seeds

The comparison uses AFF3CT v4.7.4 float in-frame SIMD Fast-SCL with a nonsystematic CRC adapter. The decoder uses native path metrics and constituent pruning. The adapter checks the CRC on the unfrozen polar input bits and rejects paths that violate frozen bits. When no eligible path survives, all AFF3CT arms use the same parity-valid OSD0 fallback. The adaptive arm tries list sizes 4, 16, and 32 until one returns a valid path. Each frame rotates through all arms in one process. CPU includes decoder setup amortized per 512-frame batch. AFF3CT arms run through the end of their selected list and the harness counts ceiling breaches. [Pinned AFF3CT release](https://github.com/aff3ct/aff3ct/releases/tag/v4.7.4)

An initial run stopped on an AFF3CT list-32 word that passed CRC but violated a frozen constraint. The checked adapter completed that 512-frame witness batch and rejected two such paths across the seven arms. The original run is excluded from the comparison. A separate evaluator drew eight new seeds after the checked source and protocol froze. The complete result uses 12,288 new distinct paired frames and all returned words passed independent syndrome checks. The adapter recorded zero rejected frozen-violating paths that had passed CRC and were eligible by path metric on the new observations.

| Decoder | Frame errors | Payload bit errors | CPU (ms) | p95 (µs) | Max (µs) | Above 500 µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| AFF3CT list 4 with OSD0 fallback | 3,072 | 95,117 | 180.62 | 29.361 | 66.656 | 0 |
| AFF3CT list 8 with OSD0 fallback | 2,424 | 74,968 | 293.85 | 38.351 | 692.383 | 1 |
| AFF3CT list 16 with OSD0 fallback | 1,952 | 60,306 | 524.27 | 61.625 | 448.711 | 0 |
| AFF3CT list 32 with OSD0 fallback | 1,596 | 49,247 | 1,076.09 | 116.736 | 1,158.480 | 1 |
| Adaptive AFF3CT 4→16→32 with OSD0 fallback | 1,596 | 49,225 | 463.63 | 150.675 | 393.801 | 0 |
| Projected OSD | 1,137 | 34,003 | 353.46 | 47.099 | 157.190 | 0 |
| SCL2-seeded projected rescue | 1,094 | 32,846 | 354.19 | 63.063 | 316.838 | 0 |

Rescue beat adaptive AFF3CT by 722:220 on discordant correct frames (exact two-sided p=5.42e-63) with 23.6% lower pooled CPU. At 1, 2 and 3 dB the paired error counts were 951/1,338, 132/246 and 11/12. At 3 dB the adaptive arm used less CPU (58.57 ms vs 78.46 ms). Rescue beat standalone projected OSD 57:14 on discordant correct frames (p=2.67e-7) with 0.2% more pooled CPU and 34% higher p95. The closest faster AFF3CT setting was list 8, 17.0% cheaper than rescue on aggregate, with 1,330 more frame errors. The evidence covers one fixture under the three equally weighted SNR points.

[Checked source manifest](UPSTREAM.sha256), [evaluator seeds](evaluator-seeds.json), [worker log](upstream-worker.log), [aggregate](upstream-receipt/result.json), [paired per-frame receipts](upstream-receipt/per-frame.jsonl.gz), [aborted-run log](upstream-aborted.log), [witness replay](failing-batch-replay.csv).

## Same-observation replay

All observation hashes matched. All five AFF3CT arms reproduced their exact frame-error counts. The clock-limited candidate arms moved by one frame for projected OSD (1,138) and six for rescue (1,088). Pooled CPU was 343.43 ms for projected, 342.08 ms for rescue, and 439.60 ms for adaptive AFF3CT. No one-frame 500 µs ceiling breach reproduced. The replay matched the direction of the pooled frame-error and CPU comparisons. [Replay result](upstream-repeat/result.json)

## Routing observation

A retrospective calculation uses AFF3CT list 4 whenever it returned a CRC-valid word, then uses the seeded rescue result on list erasure. The error counts would be 918, 118 and 10 at 1, 2 and 3 dB. Adding the measured component CPU per used arm gives 198.41, 98.83 and 54.66 ms respectively. The sum charges both setups and charges AFF3CT's OSD0 fallback on failures, so it is a routing diagnostic. An integrated hybrid needs a fresh panel and direct timing.

## Signed-zero sensitivity

The upstream SIMD hard-decision path checks the floating-point sign bit. The SPC parity reduction uses an ordered comparison to zero. A negative zero can therefore contribute differently to the two calculations. A separately built adapter uses the same ordered predicate in the SIMD hard decisions. It recovered a native failure witness and passed the independent full code-membership checks. [Signed-zero adapter and control results](../production-comparator/signed-zero/RESULT.md)

The integrated rerun used the exact held-out observation hashes. The signed-zero repair improved adaptive AFF3CT from 1,596 to 1,589 errors. Seeded rescue made 1,089 errors at 361.66 ms versus adaptive AFF3CT's 1,589 at 471.01 ms. Neither exceeded 500 µs. This is a same-observation sensitivity run. [Source manifest](ORDERED.sha256), [worker log](ordered-worker.log), [aggregate](ordered-receipt/result.json).
