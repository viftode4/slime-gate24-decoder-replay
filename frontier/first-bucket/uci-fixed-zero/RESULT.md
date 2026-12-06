# Fixed coordinates in shortened 5G NR UCI search

The shortened N128/E112 fixture sends 112 bits and recovers 16 structurally zero mother coordinates. The original code supplied high positive LLRs on those coordinates to all arms. Their weights filled all ten projected positions and erased the resolution of the global four-bit lower bound on observed coordinates. Since all valid corrections are zero on the fixed positions, all pairs had the same projection signature. The original bucket check could run past the nominal deadline while scanning that bucket. [Original replay](../uci-hybrid/RESULT.md) · [Shortened encoder check](../uci-shortened/README.md)

The fixed-zero version keeps exact channel weights on every transmitted coordinate and uses zero weight on the fixed coordinates for OSD only. It independently verifies that every unfrozen polar input basis word vanishes there and that hard decisions are zero there. Therefore a valid correction has no discrepancy on those bits and its exact objective is unchanged. CRC-SCL4 and SCL2 keep the original positive LLRs. The timing includes making the OSD-specific weight vector. Fixture and output validation are outside decoder timing in both binaries.

## Fresh evaluator comparison

Eight new evaluator-owned seeds yielded 12,288 distinct, paired AWGN frames at 1, 2 and 3 dB on vlad-kit CPU 1. Both binaries ran sequentially, with frame order rotations inside each all-arm replay. All observation hashes matched and all output words passed the full parity check. The hybrid used rescue exactly on list-4 erasures.

| Decoder | Frame errors | Payload bit errors | CPU (ms) | p95 (µs) | Max (µs) | Above 500 µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Original projected OSD | 1,204 | 31,904 | 405.76 | 66.72 | 1,131.28 | 13 |
| Original hybrid | 1,198 | 31,753 | 398.02 | 94.22 | 936.63 | 7 |
| Fixed-zero projected OSD | 1,204 | 31,906 | 293.65 | 39.33 | 91.76 | 0 |
| Fixed-zero seeded rescue | 1,203 | 31,863 | 358.29 | 57.66 | 172.45 | 0 |
| Fixed-zero hybrid | 1,178 | 31,279 | 317.22 | 66.41 | 115.87 | 0 |
| AFF3CT list 8 in fixed-zero run | 3,016 | 85,279 | 334.64 | 38.79 | 91.12 | 0 |
| Adaptive AFF3CT in fixed-zero run | 2,186 | 62,000 | 587.33 | 162.26 | 260.62 | 0 |

Against the original hybrid, the fixed-zero hybrid wins 22:2 on discordant correct frames (exact two-sided p=3.59×10⁻⁵), uses 20.3% less CPU and eliminates all seven breaches in this panel. Against adaptive AFF3CT it wins 1,082:74 (p=2.78×10⁻²³⁰) with 46.0% less CPU. The repaired projected OSD uses 7.4% less CPU than the repaired hybrid and makes 26 more frame errors (hybrid wins 30:4, p=6.16×10⁻⁶). The hybrid uses less pooled CPU than AFF3CT list 8, including the list-8 measurement from the original build (321.16 ms).

On the original shortening observations, the repair took the hybrid from 1,187 frame errors and 396.07 ms to 1,169 and 302.46 ms. Maximum CPU fell from 1,079.22 to 118.49 µs and breaches fell from three to zero. This replay diagnoses the old panel. The fresh panel above is the holdout. The checks cover shortened UCI on this host and measured latency, with no universal latency guarantee.

## Replay

Use the [native comparator dependency build](../production-comparator/README.md). From this directory use an isolated CPU available on the replay host.

```sh
sha256sum -c PROTOCOL.sha256
(cd ../uci-shortened && sha256sum -c PROTOCOL.sha256)
(cd ../uci-hybrid && sha256sum -c PROTOCOL.sha256)
bash build.sh /path/to/aff3ct /path/to/libstreampu.a ./hybrid
taskset -c 1 python3 benchmark-hybrid.py ./hybrid shortened-evaluator-seeds.json fixed-local --shortened ../uci-shortened/fixture.py
```

[Fresh paired worker log](fresh-worker.log) · [Fixed-zero per-frame data](fresh-fixed/per-frame.jsonl.gz) · [Original per-frame data](fresh-original/per-frame.jsonl.gz) · [Diagnostic worker log](diagnostic-worker.log). CPU, validity, paired discordances and timing tails were recomputed from per-frame records and the downloaded output hashes match the worker logs.
