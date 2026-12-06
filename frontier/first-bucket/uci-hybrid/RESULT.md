# CRC-erasure routing for rate-matched 5G NR UCI

Decode with signed-zero-corrected AFF3CT CRC-SCL4. Use the existing SCL2-seeded projected OSD rescue when list 4 erases. Both arms share the same all-arm hard-decision shortcut. The hybrid includes list 4, rescue and amortized decoder setup in its measured CPU. AFF3CT adaptive uses the native list sizes 4, 16 and 32, then the common OSD0 fallback. [AFF3CT v4.7.4](https://github.com/aff3ct/aff3ct/releases/tag/v4.7.4) · [Ordered SIMD correction](../production-comparator/signed-zero/RESULT.md)

The 64-bit payload uses CRC11 and a 128-bit polar mother code. Repetition transmits 144 bits and shortening transmits 112. Each fixture was independently checked with srsRAN on all 64 single-bit payloads, the zero payload and 256 random payloads. Decoder timing starts with the shared rate-recovered mother LLRs. The simulation covers BPSK AWGN and excludes the PUCCH front end. [Repetition fixture](../uci-rate-matched/RESULT.md) · [Shortened fixture](../uci-shortened/README.md)

Each panel has 12,288 distinct, paired AWGN frames, balanced at 1, 2 and 3 dB of payload Eb/N0. A separate evaluator drew eight seeds per fixture after the build source froze. GCC 13.3 ran all eight arms on vlad-kit CPU 1, rotating arm order each frame. Every output passed the full parity check. The hybrid used rescue on exactly the list-4 erasures in all four runs.

## First pass

| Fixture | Decoder | Frame errors | Payload bit errors | CPU (ms) | p95 (µs) | Max (µs) | Above 500 µs |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Repetition | AFF3CT list 8 | 2,433 | 75,639 | 277.04 | 35.64 | 131.44 | 0 |
| Repetition | Adaptive AFF3CT | 1,597 | 49,636 | 425.97 | 132.12 | 253.24 | 0 |
| Repetition | Projected OSD | 1,164 | 34,611 | 326.09 | 42.48 | 136.25 | 0 |
| Repetition | Seeded rescue | 1,126 | 33,561 | 315.64 | 53.18 | 108.69 | 0 |
| Repetition | CRC-erasure hybrid | 1,074 | 32,077 | 265.12 | 59.12 | 138.28 | 0 |
| Shortening | AFF3CT list 8 | 2,947 | 83,988 | 328.95 | 41.44 | 235.08 | 0 |
| Shortening | Adaptive AFF3CT | 2,149 | 61,413 | 583.01 | 164.04 | 288.64 | 0 |
| Shortening | Projected OSD | 1,205 | 31,937 | 408.44 | 65.01 | 1,154.23 | 13 |
| Shortening | Seeded rescue | 1,202 | 31,789 | 442.80 | 80.80 | 939.80 | 9 |
| Shortening | CRC-erasure hybrid | 1,187 | 31,461 | 396.07 | 91.27 | 1,079.22 | 3 |

Against adaptive AFF3CT, the hybrid wins 692:169 on discordant correct repetition frames (exact two-sided p=8.73×10⁻⁷⁶) and 1,066:104 on shortening (p=1.48×10⁻²⁰¹). Pooled CPU falls 37.8% and 32.1%, respectively. The hybrid also beats list 8 on pooled CPU and accuracy in repetition. In shortening list 8 uses 17.0% less CPU and makes 1,760 more frame errors.

Rescue fired on 3,494 repetition frames and 4,101 shortened frames. Compared with standalone seeded rescue, the hybrid wins 57:5 on repetition (p=3.07×10⁻¹²) and 35:20 on shortening (p=.0581). Its pooled CPU is 16.0% and 10.6% lower. Both p95 values increase. Against projected OSD, the hybrid uses less pooled CPU on both panels, with 96:6 paired wins on repetition (p=5.66×10⁻²²) and 38:20 on shortening (p=.0247). At 1 dB projected OSD uses less CPU than the hybrid on both fixtures. At 2 and 3 dB the hybrid uses less CPU than adaptive AFF3CT and standalone seeded rescue on both fixtures.

## Same-observation replay

Every observation hash matched. Against adaptive AFF3CT, the hybrid again made fewer frame errors with lower pooled CPU. Repetition was 1,071 vs 1,597 at 279.94 vs 444.40 ms. Shortening was 1,186 vs 2,149 at 402.92 vs 594.04 ms. All AFF3CT frame error counts matched exactly across replays. The candidate searches use the process CPU clock and returned different words on some frames.

Shortening breached 500 µs on three hybrid frames initially and six on replay. All three original frames breached again. Projected OSD and standalone rescue showed the same pattern, with 13 and 8 initial breaches recurring. The 16 known-zero bits are assigned high positive LLRs. Their weights zero out all transmitted-coordinate coefficients in the global 4-bit bound, and the ten heaviest dependent coordinates used for the projection are all known-zero. Valid moves have zero signature there, so they gather in one bucket. The inner scan has no clock check. Dropping structurally fixed coordinates from projection and bound scaling preserves the exact cost of every valid correction and gives a direct test of the tail mechanism.

The repetition result supports an average-CPU improvement at the tested operating points. The shortened hybrid fails the 500 µs ceiling. The paired scope covers these two UCI configurations and the AFF3CT controls above. GCD and ORBGRAND on these UCI fixtures and outside reproduction remain open.

## Replay

Use the pinned AFF3CT and dependency build in the [native comparator instructions](../production-comparator/README.md). From this directory, replace `1` with an isolated CPU available on the replay host.

```sh
sha256sum -c PROTOCOL.sha256
(cd ../uci-shortened && sha256sum -c PROTOCOL.sha256)
bash build.sh /path/to/aff3ct /path/to/libstreampu.a ./hybrid
taskset -c 1 python3 benchmark-hybrid.py ./hybrid repetition-evaluator-seeds.json repetition-local
taskset -c 1 python3 benchmark-hybrid.py ./hybrid shortened-evaluator-seeds.json shortened-local --shortened ../uci-shortened/fixture.py
```

[Repetition raw results](repetition-receipt/per-frame.jsonl.gz) · [Worker log](repetition-worker.log) · [Replay aggregate](repetition-repeat/result.json) · [Shortening raw results](shortened-receipt/per-frame.jsonl.gz) · [Worker log](shortened-worker.log) · [Replay aggregate](shortened-repeat/result.json). Aggregate CPU, validity, paired discordance and timing tails were recomputed from per-frame records. Some stored floating-point p-values underflow to zero, including the list-8 comparisons. Discordant counts are exact.
