# CRC-aided 5G NR UCI polar pilot

Projected OSD produced 430 frame errors in 53.67 ms of measured CPU. Accelerated CRC-SCL4 with OSD0 fallback produced 1,470 in 57.41 ms, and the corresponding SCL8 arm produced 1,300 in 126.48 ms. Adding a CRC-constrained SCL2 start to the OSD search produced 426 errors in 78.75 ms. The latter four-error difference was statistically unresolved by the paired test (7 vs 3 unique successes, exact two-sided p = 0.344).

## Fixture and protocol

The evaluator selected an independently generated half-payload-rate UCI fixture with 32 payload bits, 11 CRC bits, 43 polar information coordinates and 64 transmitted bits. TS 38.212 V16.11.0 §6.3.1.2.1 selects CRC11 and disables segmentation for this configuration. Section 5.1 gives the polynomial (D^{11}+D^{10}+D^9+D^5+1). Section 6.3.1.3.1 sets (n_{max}=10), (I_{IL}=0) and (n_{PC}=0). Section 5.3.1 gives (n_1=6), (n_2=9), (n=6) for (K=43,E=64). The replay selects the 43 most reliable positions below 64 from Table 5.3.1.2-1. The source PDF's SHA-256 was `bcbca888934d0b33ce36399706dc34b9d8f5eda8109c5bf107b57bb65460adac`. [ETSI TS 138 212 V16.11.0](https://www.etsi.org/deliver/etsi_ts/138200_138299/138212/16.11.00_60/ts_138212v161100p.pdf)

The simulator applies both the sub-block permutation and the triangular coded-bit interleaver ((I_{BIL}=1)) from §5.4.1 and §6.3.1.4.1. With (E=N=64), the rate-selection buffer is read once, without puncturing, shortening or repeated coordinates. The channel produces independent BPSK AWGN samples in transmitted order. It feeds the decoders deinterleaved, quantized LLRs. Timing excludes that common front end and the simulation has no PUCCH resource mapping. Eb/N0 is defined per payload bit.

The frozen manifest `PROTOCOL.sha256` records sources, fixture, arms and four fresh evaluator-drawn 96-bit seeds before execution. Each arm saw the same 2,048 observations at each of 1, 2 and 3 dB. The runner verified all 6,144 observation vectors were distinct. The single process rotated arm order per frame. CPU was measured on vlad-kit CPU 0 (AMD EPYC Rome, GCC 13.3). Code setup is amortized across each 512-frame batch.

## Decoder results

| Decoder | Frame errors | Erasures | Payload-bit errors on returned words | Codeword-bit errors on returned words | CPU (ms) | p95 (µs) | Max (µs) |
|---|---:|---:|---:|---:|---:|---:|---:|
| Accelerated CRC-SCL4 | 2,132 | 2,129 | 40 | 40 | 57.619 | 12.679 | 61.370 |
| Accelerated CRC-SCL8 | 1,726 | 1,717 | 138 | 124 | 149.884 | 34.878 | 112.964 |
| Accelerated CRC-SCL4 with OSD0 fallback | 1,470 | 0 | 22,492 | 25,300 | 57.409 | 15.610 | 73.569 |
| Accelerated CRC-SCL8 with OSD0 fallback | 1,300 | 0 | 19,919 | 22,396 | 126.478 | 32.133 | 176.186 |
| Dynamic CRC-SCL4 | 2,140 | 0 | 27,747 | 56,726 | 93.852 | 21.196 | 106.802 |
| Dynamic CRC-SCL8 | 1,729 | 0 | 22,951 | 42,592 | 161.082 | 36.739 | 176.125 |
| Projected OSD | 430 | 0 | 6,437 | 6,540 | 53.670 | 14.369 | 109.100 |
| Dynamic CRC-SCL2 plus seeded projected rescue | 426 | 0 | 6,376 | 6,496 | 78.745 | 23.827 | 92.909 |

Frame errors include erasures. Bit errors on frame erasures are undefined. Every returned word passed the code checks. No measurement exceeded the 500 µs outer ceiling and no list timed out. Against CRC-SCL4 with OSD0 fallback, projected OSD used 6.5% less total CPU in the first run, produced 1,062 exclusive successes against 22 (exact two-sided p = 4.17e-281). Against the corresponding SCL8 arm projected OSD used 57.6% less first-run total CPU and produced 900 exclusive successes against 30 (p = 6.07e-224).

| Eb/N0 (dB) | SCL4 + OSD0 frame errors | SCL8 + OSD0 frame errors | Projected frame errors | Rescue frame errors |
|---|---:|---:|---:|---:|
| 1 | 953 | 882 | 352 | 349 |
| 2 | 414 | 341 | 71 | 70 |
| 3 | 103 | 77 | 7 | 7 |

The post-filtered list arms use min-sum SCL with rate-zero, repetition and small multibit constituents. The SCL4 implementation also uses dedicated top-four Rate-1 and SPC shortcuts. The SCL8 implementation expands larger high-rate nodes through its ordinary recursion when a small constituent is unavailable. The dynamic CRC comparison uses rate-zero and repetition acceleration and propagates the eleven CRC equations as dynamic frozen bits. The rescue arm starts with dynamic CRC-SCL2, invokes up to 60 µs of bounded OSD if incumbent cost reaches 24 nats or if the list has no certified word, and keeps a correction with no higher objective. The 2,730 rescue invocations all improved that incumbent's objective. The 14-nat OSD limit in the frozen protocol is the order-zero early-return threshold. Projected alone was faster with a statistically unresolved frame-error difference.

On 512 small exact controls, SCL8, SCL8 with fallback and dynamic SCL4/8 all reproduced the exhaustive minimum channel objective of a CRC-constrained polar code. This pilot covers one UCI fixture and the implemented list sizes and shortcuts. It does not establish a result against optimized larger, adaptive or CRC-aware external implementations.

## Same-host timing repeat

The same binary reproduced all 12 holdout batch digests and the per-arm frame-error and erasure counts. Projected OSD used 53.107 ms with p95 13.933 µs, versus 57.462 ms and 15.658 µs for CRC-SCL4 with OSD0 fallback. The total CPU reduction was 7.6%. CRC-SCL8 with fallback used 125.904 ms with p95 32.014 µs. Rescue used 77.248 ms with p95 22.328 µs. The returned repeat file hashes matched the remote receipt, and the aggregate was recomputed from the per-frame metrics. The repeat uses the same streams for timing reproducibility.

## Reproduction

```sh
sha256sum -c PROTOCOL.sha256
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror decode.cpp -o decode
taskset -c 0 python3 replay.py ./decode result.json per-frame.jsonl.gz
```

`result.json` reports per-SNR errors, CPU, tails, paired counts and erasures. `per-frame.jsonl.gz` retains all metrics, and `offhost.log` records successful execution and output digests. Both returned files matched their remote SHA-256, and the aggregate and per-SNR results were recomputed from per-frame records.
