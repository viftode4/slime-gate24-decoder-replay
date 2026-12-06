# Soft-weight GCD with the published DAI criterion

The DAI arm generates free-coordinate flips in increasing exact quantized soft weight. It stops before scoring the next pattern when the incumbent cost is at most the pattern's partial cost plus the conditional expected dependent-coordinate cost. The expectation uses the calibrated natural LLR scale. This follows Algorithm 2 and Equation 17 of Wang et al. The comparison uses a reliability-adaptive basis, prescored order-zero candidate, and the same exact discrepancy used by projected OSD. A DAI stop never confers an ML certificate. The adaptive control uses the same kernel and its admissible partial-cost stop with no expected-cost term. The accessible ORB-GCD record describes an integer DAI rule, which is a separate comparison. [Wang et al. soft-weight GCD](https://arxiv.org/html/2511.12108v3#S4.SS2) · [ORB-GCD record](https://scholars.cityu.edu.hk/en/publications/ordered-reliability-bits-guessing-codeword-decoding-of-short-code/)

The comparison ran sequentially on pinned CPU 1 on vlad-kit with GCC 13.3. Each point uses 4,096 paired BPSK/AWGN observations per code split evenly across 1 and 2 dB. The calibration and frame seeds are disjoint, and the calibration and sources were recorded before drawing evaluation seeds. CPU is summed process time in milliseconds. Each cell gives frame errors and CPU. Both OSD arms use a 255 µs search cutoff and both GCD arms use cutoffs calibrated separately.

| Code | Panel | Projected | Extended zero | Adaptive GCD | Soft GCD with DAI |
| --- | --- | ---: | ---: | ---: | ---: |
| BCH (127,64) | Closest CPU | 524 / 100.01 | 513 / 96.94 | 1,106 / 106.95 | 877 / 107.58 |
| BCH | Upper CPU | 523 / 100.28 | 512 / 96.48 | 1,062 / 113.86 | 845 / 114.38 |
| BCH | 440 µs GCD cutoff | 524 / 113.99 | 512 / 108.67 | 453 / 1,631.91 | 451 / 470.95 |
| CCSDS (128,64) | Closest CPU | 478 / 99.91 | 468 / 96.56 | 1,120 / 100.90 | 875 / 104.81 |
| CCSDS | Upper CPU | 479 / 100.27 | 469 / 96.76 | 1,080 / 107.39 | 843 / 111.03 |
| CCSDS | 440 µs GCD cutoff | 477 / 116.78 | 470 / 111.07 | 456 / 1,659.00 | 461 / 476.28 |

The 1% calibration target did not land exactly on the fresh panels. At the closest measured point, soft GCD with DAI spent 11.0% more CPU on BCH and 8.5% more on CCSDS than extended zero, and made more frame errors on both. At the longer cutoff, soft DAI spent 4.3 times the extended-zero CPU and made fewer errors on both. At that cutoff adaptive GCD and soft DAI took similar numbers of frame errors, and DAI used about 29% of the CPU. All tested outputs passed parity. Only the longest GCD arms breached the 500 µs outer measurement limit, once for each BCH GCD arm and twice for adaptive GCD on CCSDS. All 256 small-code exhaustive controls passed the objective and certificate checks.

```sh
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
taskset -c 1 python3 benchmark.py decode fresh-receipt
```

[Fresh sources and calibrations](receipt/manifest.json) · [Seeds](receipt/seeds.json) · [Receipt hashes](SHA256SUMS) · [Worker log](offhost.log)
