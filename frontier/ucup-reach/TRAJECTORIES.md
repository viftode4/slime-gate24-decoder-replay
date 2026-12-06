# UCup reach from multiple trajectory endpoints

The archived vote and six parity-reencoded trajectory endpoints were replayed on the same 520 public and generated examples. All arms used the vote's common 16-position pool and scored exactly 64 distinct non-vote words using exact PAM likelihood. The even allocation cycled through the endpoints for each rank-sum pattern, including the unmodified endpoints. The half-vote allocation reserved the first 32 slots for vote repairs and filled the rest by the same rotation. The replacement threshold remained one natural log unit.

| Arm | Public information-bit errors | Generated information-bit errors | Total information-bit errors | Frame errors | Truth reached |
| --- | ---: | ---: | ---: | ---: | ---: |
| Archived vote | 5,362 | 1,701 | 7,063 | 358 | — |
| Vote-only rank-sum | 5,299 | 1,653 | 6,952 | 332 | 82 |
| Even allocation | 5,423 | 1,703 | 7,126 | 333 | 75 |
| Half reserved for vote | 5,410 | 1,699 | 7,109 | 333 | 79 |

Among the 358 original frame errors, adding raw endpoints increased the number within three information flips from 103 to 111, and within three flips in the shared pool from 88 to 90. Neither allocation reached an extra transmitted word within its budget. The even and half-vote arms lost seven and three words reached by vote-only rank-sum. Their scoring loops also took 1.97 s and 1.34 s on vlad-kit versus 0.51 s for vote-only repair, excluding shared preparation. The 64-score limit matches candidate counts. Farther endpoints entail longer correction masks in this Python scorer.

The observed bottleneck is the choice of starting words. The trace's endpoints preserve the hard information coordinates and discard the original parity coordinates before re-encoding. A follow-up can use a reliability-dependent parity projection of the full soft endpoints and first compare reach before splitting the budget. The reported cases are offline traces. [Aggregate](trajectory.json) · [Frozen code](trajectory-run/repair.py) · [Prior vote study](RESULT.md)
