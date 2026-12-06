# Projected OSD versus certified GCD on the half-rate codes

The audit compares the existing 255 µs projected OSD arm to adaptive GCD with generous work limits on the same quantized BPSK AWGN observations. A separately initialized random draw supplied eight distinct 96-bit seeds before execution. Each code has four streams at each of 1 and 2 dB with 128 frames per stream. The protocol hashes identify the source, seeds and both checked code matrices. [Frozen streams](streams.json) · [Protocol hashes](PROTOCOL.sha256)

The GCD search starts with the valid projected OSD answer as an upper bound and also considers its order-zero center. It enumerates distinct free-coordinate error patterns in increasing partial weight. Partial weight is a lower bound on full discrepancy because dependent-coordinate weights are nonnegative. The search certifies the optimum objective when the pending lower bound reaches the incumbent, or when the queue is empty. It records certifications by 131,072 visits, then continues the same heap through 524,288 visits. A capped search reports its best valid word and pending lower bound. The transmitted word is never an incumbent. The measured GCD CPU covers the extra search after sharing frame construction and basis with projected OSD. This is a diagnostic at unequal CPU. [Zheng and Ma](https://arxiv.org/abs/2405.03252)

An exact certificate concerns the likelihood objective at the chosen quantization. When the transmitted word ties that objective and differs from the returned word, it is also ML. The audit therefore keeps returned-word correctness, objective recovery and whether the transmitted word achieves the optimum as distinct numeric outcomes.

| Code | Eb/N0 | Frames | Projected / GCD FE | Projected / GCD information-bit errors | Certified / undecided | GCD-only correct, certified / undecided | Projected-only correct, certified / undecided | Projected misses with truth preferred |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| bch-127-64 | 1.0 | 512 | 105 / 44 | 1,577 / 674 | 202 / 310 | 3 / 60 | 0 / 2 | 68 |
| bch-127-64 | 2.0 | 512 | 8 / 3 | 105 / 37 | 390 / 122 | 1 / 5 | 0 / 1 | 6 |
| bch-127-64 | All | 1,024 | 113 / 47 | 1,682 / 711 | 592 / 432 | 4 / 65 | 0 / 3 | 74 |
| ccsds-128-64 | 1.0 | 512 | 108 / 60 | 1,566 / 886 | 192 / 320 | 4 / 51 | 0 / 7 | 61 |
| ccsds-128-64 | 2.0 | 512 | 17 / 4 | 245 / 53 | 400 / 112 | 0 / 14 | 0 / 1 | 14 |
| ccsds-128-64 | All | 1,024 | 125 / 64 | 1,811 / 939 | 592 / 432 | 4 / 65 | 0 / 8 | 75 |

A valid GCD codeword achieved strictly higher likelihood on 89 of the 113 projected BCH errors and 88 of the 125 projected CCSDS errors. Those 177 counterexamples disprove projected ML on the corresponding frames regardless of eventual GCD certification. The other 61 projected errors remain undecided. The transmitted word itself beat projected OSD on 149 projected errors. That direct comparison is independent of whether the exact search finished.

The lower work tier certified 443 BCH and 457 CCSDS frames. The higher tier increased each total to 592. All certified GCD outputs recovered the transmitted word on these streams. The uncertified GCD outputs contain all 111 GCD frame errors, and none of those 111 had the transmitted word score strictly higher than GCD's incumbent. The certified subset overrepresents easier observations. It gives no unconditional ML frame-error rate. Projected produced 3,321 and 3,578 full-codeword bit errors on BCH and CCSDS. GCD produced 1,425 and 1,898.

On vlad-kit with GCC 13.3 and one pinned core, projected total CPU was 34.488 ms on BCH and 32.838 ms on CCSDS. GCD's additional search used 50.380 s and 49.187 s. Projected p95 was 52.981 µs and 48.065 µs. GCD's additional-search p95 was 126.085 ms and 122.400 ms. All 128 exhaustive 18-bit controls returned the optimum objective. All 2,048 evaluation frame pairs passed both syndrome and objective checks. The output hashes, matrix hashes and total per-frame receipt count were verified after transfer. [Aggregate](result.json) · [Per-frame receipts](per-frame.jsonl.gz) · [Worker log](offhost.log)

Reproduce from this directory using the checked sibling `gcd-fixed` sources and fixtures.

```sh
sha256sum -c PROTOCOL.sha256
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror audit.cpp -o audit
python3 run.py audit streams.json result.json per-frame.jsonl.gz
```

## Replay the better transmitted words

A second replay regenerated all 2,048 observations from receipt seeds, checked every input checksum and exact transmitted-word objective, and reconstructed each transmitted word from its free-coordinate correction. It ran no candidate search. Compilation plus replay took 3.82 seconds of wall time on vlad-kit. The hub and vlad-kit produced identical aggregates.

| Code | Better transmitted words | Order 3 | Order 4 | Order 5 | Order-3 with no disagreement on the 10 projected pivots |
| --- | ---: | ---: | ---: | ---: | ---: |
| BCH (127,64) | 74 | 55 | 18 | 1 | 27 |
| CCSDS (128,64) | 75 | 63 | 12 | 0 | 29 |

The 56 zero-residual triples include 13 with free-rank sum above 72. That sum is the cap of the separate rank-sum baseline. It is not a cutoff in the projected mask enumeration. The replay shows that the 56 triples belong to the first mask bucket if the triple phase reaches it. The receipt alone does not distinguish an early gate, deadlines and visitation order within that bucket. This is a retrospective search diagnostic, and the 149 transmitted witnesses are a subset of the 177 failures with a known better valid word. [Aggregate](reach-vlad-kit.json)

```sh
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror reach.cpp -o reach
python3 reach.py reach per-frame.jsonl.gz
```
