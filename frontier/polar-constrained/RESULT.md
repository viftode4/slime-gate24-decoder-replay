# CRC-constrained list search and seeded polar rescue

On two 8,192-frame batches of the NR UCI CRC11 fixture, projected OSD made fewer frame errors and used less measured EPYC CPU than dynamically constrained SCL at list sizes 4, 8, and 16. The CRC constraints now propagate into the list search, so each completed list produces valid words without CRC erasures. The earlier CRC-free result still favors SCL4 in frame errors. Seeding the rescue improved the CRC11 hybrid, while projected OSD alone remained better at the tested point.

## vlad-kit results

Each cell gives frame errors and total CPU in milliseconds. “Replay” uses the eight batch digests retained from the previous paired comparison. “Fresh” uses eight new batches, with 4,096 frames at each of 1 and 2 dB per fixture. Each row of each panel uses the same observations. GCC 13.3 compiled the arms into one binary and the runner rotated their order each frame.

| Decoder | CRC11 replay | CRC11 fresh | CRC-free replay | CRC-free fresh |
|---|---:|---:|---:|---:|
| Projected v2, 255 µs deadline | 976 / 195.07 | 946 / 213.04 | 1,624 / 176.06 | 1,580 / 170.20 |
| Projected v2, 28 µs deadline | 1,547 / 209.30 | 1,730 / 213.91 | 1,926 / 203.60 | 1,863 / 201.58 |
| Projected v2, 40 µs deadline | 1,047 / 201.22 | 1,081 / 216.97 | 1,650 / 188.13 | 1,598 / 180.96 |
| Ordinary SCL4 with OSD0 fallback | 2,603 / 258.73 | 2,588 / 280.25 | 1,371 / 205.87 | 1,283 / 200.24 |
| SCL4 with dynamic CRC | 2,919 / 230.63 | 2,915 / 248.51 | 1,371 / 211.72 | 1,283 / 205.43 |
| SCL8 with dynamic CRC | 2,185 / 403.64 | 2,210 / 430.76 | 1,277 / 366.19 | 1,206 / 356.51 |
| SCL16 with dynamic CRC | 1,723 / 693.63 | 1,722 / 738.75 | 1,240 / 622.97 | 1,179 / 609.37 |
| SCL2 + unseeded rescue | 2,010 / 220.68 | 2,060 / 234.57 | 1,379 / 132.72 | 1,311 / 127.34 |
| SCL2 + seeded rescue | 1,835 / 205.46 | 1,918 / 219.32 | 1,381 / 118.55 | 1,309 / 112.40 |

On fresh CRC11 frames, projected v2 had 2,043 unique wins against dynamic SCL4’s 74, and 944 against dynamic SCL16’s 168. Seeded rescue saved 6.5% CPU and made 142 fewer errors than unseeded rescue (296 versus 154 unique wins, exact two-sided p = 2.06×10⁻¹¹). The same comparison on the CRC-free fixture saved 11.7% CPU and made two fewer errors (two versus zero unique wins, p = 0.500). Against ordinary SCL4, fresh CRC-free seeded rescue used 43.9% less CPU and made 26 more errors (125 versus 151 unique wins, p = 0.132). This does not establish accuracy equivalence. The short projected deadlines degraded accuracy without reducing aggregate measured CPU in this executable. Earlier timings gave SCL4 a CPU advantage over projected v2 on the CRC-free fixture, so the timing ordering there depends on the replay. [Original CRC-free comparison](../polar-scl/RESULT.md) · [Earlier CRC11 results](../polar-rescue/RESULT.md)

## Laptop replay

The laptop ran the same source manifest and reproduced all 16 retained observation digests. It drew separate fresh streams. On those CRC11 streams projected v2 made 999 errors at 457.45 ms, compared with dynamic SCL4's 2,935 at 529.73 ms and dynamic SCL16's 1,802 at 1,299.03 ms. On fresh CRC-free frames seeded rescue made 1,299 errors at 357.03 ms versus 1,292 at 499.54 ms for SCL4. All outputs were parity-valid. The laptop had 1,322 measurements above the 500 µs outer ceiling across 327,680 outputs, so this is a portability check under observed load. Nineteen comparisons to standalone SCL2 had a worse seeded objective when at least one of the separately timed lists was incomplete. No rescue phase raised its own incumbent cost. [Laptop receipt](laptop-result.json) · [Terminal log](laptop.log)

## Implementation and verification

For each CRC codeword check, the runner substitutes the polar transform to obtain a parity equation on the polar input. Its last coordinate is determined by earlier bits. The decoder applies that rule to each live path, retains the rate-zero and repetition shortcuts, and reranks the completed paths by exact channel disagreement. The rules have distinct last coordinates on this fixture. On the CRC-free fixture, dynamic SCL is the same list search with decision tracking and no CRC equations. This is an application of dynamic frozen symbols to the existing fixture. [Trifonov and Miloslavskaya](https://arxiv.org/abs/1511.01646)

The seeded arm inserts the valid SCL2 word and its already computed cost into bounded OSD as the initial pruning incumbent. It still uses the order-zero basis center to enumerate corrections. The current upper bound also informs adaptive stopping, so tighter pruning can change the patterns reached before the clock limit. The runner checks that seeded search never increases its own incumbent’s cost and that its final cost is at most that of the paired standalone SCL2 whenever both SCL2 lists complete. The dynamic list-16 search equaled exhaustive ML on all 512 small-code controls, including paths where one dynamically frozen symbol depends on another. All 327,680 words in the four EPYC comparison panels passed parity checks and stayed within 500 µs. The fresh seeds were drawn by the benchmark runner after source hashing. External evaluation and the main equal-CPU claim across all code families remain open. [EPYC receipt](epyc-result.json)

```sh
sha256sum -c SHA256SUMS
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
python3 benchmark.py ./decode ../polar-rescue/receipt/result evaluation.json
```
