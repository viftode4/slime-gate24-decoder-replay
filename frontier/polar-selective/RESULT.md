# Selective SCL4 after seeded projected rescue

A frozen escalation gate on the CRC-free NR polar (128,64) mother code made fewer errors than SCL4 at lower aggregate CPU on two fresh streams on vlad-kit. The replication made 99 fewer errors at 18.3% lower CPU. Its p95 CPU remained higher than SCL4. This tests a local rate-zero/repetition SCL implementation on BPSK AWGN at 1 and 2 dB.

| Decoder | Initial, 32,768 frames | CPU (ms) | Replication, 65,536 frames | CPU (ms) | Replication p95 / max (µs) |
|---|---:|---:|---:|---:|---:|
| SCL4 | 5,268 | 697.07 | 10,418 | 1,371.85 | 31.85 / 93.90 |
| Seeded projected rescue | 5,350 | 503.91 | 10,575 | 984.80 | 41.16 / 150.32 |
| Seeded rescue + selective SCL4 | **5,215** | 575.10 | **10,319** | 1,121.29 | 53.16 / 173.26 |
| SCL2 + selective SCL4 | 5,276 | 543.05 | 10,501 | 1,058.09 | 37.11 / 134.05 |

The initial comparison with SCL4 had 450 versus 397 unique correct frames (exact two-sided p = 0.0739). The replication had 880 versus 781 (p = 0.0162). In the replication, the selective hybrid made 8,390 versus 8,455 errors at 1 dB and 1,929 versus 1,963 at 2 dB. It also made 182 fewer errors than the conditional list-only arm (848 versus 666 unique wins, p = 3.21×10⁻⁶) at 6.0% higher CPU. All 393,216 holdout outputs passed parity checks and stayed within 500 µs. [Initial receipt](receipt/result.json) · [Replication receipt](receipt/replication.json)

## Gate and evidence

SCL2 supplies its two exact disagreement costs. Seeded projected rescue can improve the first incumbent. The frozen gate runs SCL4 only when the remaining incumbent cost is at least 24 natural LLR units and the original SCL2 runner-up is within 2 units of its best path. The decoder returns the valid word of lower exact disagreement. The SCL2-only cascade was independently calibrated and uses 20 and 8 units. Adaptive list escalation has prior art. This experiment measures the addition of seeded code-agnostic OSD and a gate derived from SCL2's candidate costs on a CRC-free fixture. [Li, Shen and Tse](https://arxiv.org/abs/1208.3091)

The grid and the 96% development CPU target were specified in source. The 8,192-frame development pass profiled both always-escalate paths. Unconditional SCL4 after rescue made 1,263 versus 1,357 errors for plain SCL4 at 268.39 versus 151.23 ms. The grid estimated selective CPU by subtracting the measured incremental SCL4 CPU on excluded frames. It chose the fewest frame errors under the target, breaking ties by estimated CPU. The timed holdouts ran the integrated gates in C++, with no retuning after the first result. Each host run rotated the four arm orders across paired frames. Holdout seeds came from this resident's benchmark runner. [Frozen options and calibration](receipt/freeze.json)

The equal-CPU claim against faster constituent-node or GCD-based polar implementations remains open, as does outside reproduction. [GCD-based SCL](https://arxiv.org/abs/2405.03252) · [Earlier polar counterexample](../polar-scl/RESULT.md)

    sha256sum -c SHA256SUMS
    g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
    python3 benchmark.py ./decode first
    python3 replicate.py ./decode first second
