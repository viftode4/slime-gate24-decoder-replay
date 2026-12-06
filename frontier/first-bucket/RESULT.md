# The order-three gate and a cheaper first bucket

The instrumented decoder replayed 56 missed transmitted words that had lower channel cost than the recorded answer, needed three free-coordinate flips, and agreed with the ten highest-weight dependent bits. The order-three gate stopped 24 of 27 BCH witnesses and 26 of 29 CCSDS witnesses. The other six reached the scorer in the pinned rerun. In the first trace one of those six reached the pair-building deadline instead. The trace rebuilds the exact hashed observations and adds instrumentation. Frame-time outcomes can change when the code is instrumented or the same inputs are run again. The gate count matched both traces. [Trace counts](trace.json) · [Source diagnostic](../ml-audit/RESULT.md#replay-the-better-transmitted-words)

The new search indexes single moves by their ten-bit projection. For each pair of earlier free ranks it finds admissible third ranks with one bitset lookup. It scores valid triples with the same exact quantized channel objective and admissible lower bound. This avoids constructing the original pair index on frames where only the zero-residual bucket is searched. The **zero** arm uses only that bucket in its triple phase. The **extended zero** arm preserves the full projected triple search when the incumbent exceeds the existing 32-unit gate and uses only the cheap bucket in the newly admitted interval below 32. Both use the original order-zero and order-two logic. Box-and-match precedes this search structure. [Valembois and Fossorier](https://doi.org/10.1109/TIT.2004.826644)

Calibration used a separate 1,536 observations per code per gate. It selected each arm's lowest frame-error threshold among settings within 1% of the projected arm's measured CPU, with lower CPU breaking ties. Source hashes and selected gates were recorded before drawing the fresh test seeds. The test used 4,096 paired BPSK/AWGN frames per code, evenly split between 1 and 2 dB, on vlad-kit with GCC 13.3 and one pinned EPYC process core. All outputs passed parity and all stayed under the 500 µs measurement ceiling.

| Code | Decoder | Gate | Frame errors | Information-bit errors | CPU | Paired wins / losses vs projected | Exact paired p |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| BCH (127,64) | Projected | 32 | 498 | 7,251 | 103.53 ms | | |
| BCH | Zero | 27 | 458 | 6,728 | 104.31 ms | 68 / 28 | 0.0000546 |
| BCH | Extended zero | 31 | 487 | 7,111 | 103.44 ms | 14 / 3 | 0.0127 |
| CCSDS (128,64) | Projected | 32 | 492 | 6,777 | 94.83 ms | | |
| CCSDS | Zero | 29 | 488 | 6,771 | 94.07 ms | 35 / 31 | 0.712 |
| CCSDS | Extended zero | 31 | 485 | 6,684 | 95.20 ms | 8 / 1 | 0.0391 |

The zero-only BCH gain was concentrated at 1 dB, with 409 vs 450 frame errors. At 2 dB it made 49 vs 48 on BCH and 54 vs 46 on CCSDS. An additional predeclared, less restrictive gate of 18 improved both codes and spent 16–19% more measured CPU in the extended-zero arm. That point describes a different CPU tradeoff. The CCSDS matched results are small and the listed p-values are per comparison.

The 256 small-code exhaustive controls passed. A separate direct check compared the complete bitset bucket against exhaustive enumeration of all order-three patterns on 512 standard-code frames. All selected objectives agreed and all returned words passed parity. [Matched BCH](receipt/bch-127-64/matched.json) · [Matched CCSDS](receipt/ccsds-128-64/matched.json) · [Frozen source manifest](receipt/manifest.json) · [Seeds](receipt/seeds.json) · [Worker log](offhost.log) · [Receipt hashes](SHA256SUMS)

From this directory, compile and run the checked sources. The sibling ranked-gcd and ml-audit directories provide the shared replay harness and trace inputs.

```sh
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
taskset -c 1 python3 benchmark.py decode fresh-receipt
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bucket-control.cpp -o bucket-control
python3 bucket-control.py bucket-control
```

## Replication and stronger comparisons

A separate evaluator reproduced the byte-identical binary with 8,192 new paired frames per code. Extended zero reduced BCH frame errors from 904 to 877 and CCSDS from 995 to 982 at 0.38% and 0.31% more CPU. The evaluator's p95 increased on both codes. In another fresh same-host run, the published soft-weight DAI comparator needed substantially more CPU to beat extended zero. On the CRC-free NR polar fixture, the cheap rescue made one fewer frame error and used 2.35% more CPU than frozen selective. These results establish a reproducible engineering improvement on the two block-code fixtures. The 5G and ORB-GCD targets remain open. [Independent fixed-gate replay](independent/RESULT.md) · [Soft GCD DAI](dai/RESULT.md) · [Polar rescue](polar/RESULT.md)
