# Paired polar rescue and CRC11 comparison

On the CRC-free polar mother code, the gated SCL2 rescue made eight more frame errors than SCL4 and used 26% less CPU. The full-budget rescue made 54 fewer errors and used 69% more CPU. Projected OSD alone still lost to SCL4 on both accuracy and CPU. On the CRC11 fixture, projected OSD used less measured CPU and made fewer errors than CA-SCL4 with a valid order-zero fallback in the primary panel. The separate list-size replay found a faster list-4 erasure setting with more errors.

## Primary panel

Each fixture used 8,192 fresh paired frames, evenly split between 1 and 2 dB on BPSK AWGN. Times are summed per-frame CPU on vlad-kit (AMD EPYC Rome, GCC 13.3). The decoder constructs the order-zero fallback when the completed CRC-aided list contains no valid candidate. Rescue runs bounded projected OSD if SCL2 finds no CRC-valid path or its exact weighted disagreement exceeds the gate. It keeps the cheaper valid word.

| Fixture | Decoder | Frame errors | CPU (ms) |
|---|---|---:|---:|
| Polar mother (128,64) | Projected OSD v2 | 1,621 | 213.59 |
| | SCL2 | 1,640 | 93.10 |
| | SCL4 | 1,371 | 175.18 |
| | Gated SCL2 rescue | 1,379 | 129.73 |
| NR UCI CRC11 (128,64 payload) | Projected OSD v2 | 978 | 236.04 |
| | CA-SCL2 | 3,326 | 158.98 |
| | CA-SCL4 | 2,603 | 246.12 |
| | Gated CA-SCL2 rescue | 2,366 | 229.02 |

Mother-code rescue had 137 rescue-only wins and 145 SCL4-only wins (exact two-sided p = 0.677). This trial does not establish accuracy equivalence. With a 200 µs rescue allowance, the corresponding CPU was 327.76 versus 194.08 ms, with 144 versus 90 wins (p = 0.000504). On CRC11 the primary rescue had 715 rescue-only versus 478 CA-SCL4-only wins (p = 7.14e-12). At the next allowance it achieved 932 errors at 265.27 ms against projected OSD's 975 at 222.83 ms. All 196,608 primary outputs across the three panels passed every parity check and stayed within the 500 µs outer ceiling.

## CRC11 list-size replay

The replay used the eight identical held-out CRC observation batches and reran all arms in one executable. A CRC erasure counts as a frame error. The four CA-SCL rows without erasure scoring use an order-zero fallback when needed. The 2,912 erasures from list-4 account for all frames without either a CRC-valid survivor or an already-valid hard decision.

| Decoder | Frame errors | CPU (ms) | p95 / max (µs) |
|---|---:|---:|---:|
| Projected OSD v2 | 976 | 247.77 | 49.41 / 156.84 |
| CA-SCL4, erasures | 2,919 | 217.05 | 38.41 / 106.04 |
| CA-SCL4 | 2,603 | 220.06 | 45.73 / 160.47 |
| CA-SCL8 | 2,034 | 433.63 | 78.12 / 209.96 |
| CA-SCL16 | 1,640 | 720.31 | 123.03 / 251.46 |
| CA-SCL32 | 1,312 | 1,267.22 | 209.23 / 355.87 |

The CA-SCL4 CPU ordering varied between replays. All word-returning arms remained parity-valid, and all arms stayed within 500 µs. Projected OSD returned slightly different error counts across repeats because it uses time limits. The tested CA-SCL decoders apply CRC after list search. This experiment leaves CRC-constrained list search and external reproduction open. The earlier CRC-free SCL4 advantage and BCH/CCSDS budget crossovers remain relevant. [CRC-free SCL replay](../polar-scl/RESULT.md) · [BCH and CCSDS results](../STRONGER-BASELINES.md)

## Fixtures and reproduction

The CRC-free fixture uses the 64 most reliable length-128 NR information positions. The CRC11 fixture uses A=64 payload bits, K=75 polar input bits after CRC, and E=N=128, with 53 frozen positions and 11 CRC constraints. Its ranks, CRC polynomial, and disabled input interleaver follow TS 38.212. Decoder coordinates absorb the permutation-only rate matching at this length on the memoryless channel. The fixture checks encoding and parity with all 64 unit payloads and matrix rank 64. Receipt bit-error counts refer to systematic code coordinates. [ETSI TS 138 212 V19.3.0, §§5.1, 5.3.1, 6.3.1](https://www.etsi.org/deliver/etsi_ts/138200_138299/138212/19.03.00_60/ts_138212v190300p.pdf)

The source and calibration digests were recorded before drawing new seeds. Calibration searched 25 gate/deadline pairs on separate observations and selected lowest frame error under 96% and 114% of SCL4 CPU. The primary settings were 24 natural LLR units and 60 µs for the mother code, and 40 units and 16 µs for CRC11. Both the primary sweep and list-size replay verify observation digests. The same resident ran all experiments. [Primary receipts](receipt/result) · [List-size receipt](crc-check/epyc-result.json)

From this directory, verify the source and build the primary runner. Run the same first two commands in `crc-check` to build the list-size runner, then use its second invocation below with the retained primary observations.

```sh
sha256sum -c SHA256SUMS
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
python3 benchmark.py ./decode fresh-result
# In crc-check, after building there
python3 benchmark.py ./decode ../receipt/result list-size-replay.json
```
