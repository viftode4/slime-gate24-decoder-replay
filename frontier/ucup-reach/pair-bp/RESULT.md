# Gray-PAM belief propagation on the UCup fixtures

On 520 archived frames, normalized min-sum produced candidate words outside the submission 09 vote's immediate neighborhood. A joint Gray-PAM demapper supplied the two bits of each symbol with extrinsic messages from the parity checks. The scalar comparator reused the supplied marginal LLRs on each round. Both used normalization 0.8, message damping 0.2, and the same three snapshots at iterations 10, 25 and 50. Each snapshot was re-encoded from its systematic bits and checked against the exact reconstructed PAM likelihood. A candidate replaced the vote if it improved the likelihood by more than one natural log unit.

| Output | Public FE / bit errors (400 frames) | Generated FE / bit errors (120 frames) | All FE / bit errors | Candidate CPU |
| --- | ---: | ---: | ---: | ---: |
| Submission 09 vote | 274 / 5,362 | 84 / 1,701 | 358 / 7,063 | — |
| Scalar min-sum + vote | 225 / 2,333 | 70 / 303 | 295 / 2,636 | 2.598 s |
| Joint Gray-PAM min-sum + vote | 213 / 1,883 | 69 / 236 | 282 / 2,119 | 5.581 s |

The joint decoder reached the transmitted word on 82 of the 358 frames where the vote was wrong, versus 69 for scalar min-sum. Within three information flips, the corresponding counts were 270 and 231. The final paired comparison was 19 joint-only correct to 6 scalar-only correct (exact two-sided p=0.0146), comprising 16 to 4 public and 3 to 2 generated. The scalar and joint selectors rescued 65 and 79 frames while introducing 2 and 3 frame errors. The previous exact vote-local repair yielded 331 FE and 6,945 bit errors on these same fixtures.

The candidate timings are C++ process CPU on vlad-kit (AMD EPYC Rome, GCC 13.3). The Python selector added 1.076 s for scalar and 1.080 s for joint, excluding shared likelihood preparation and baseline vote generation. The 50-iteration joint arm used 2.15 times the candidate CPU. The generated examples were reused, and their frame-error difference was one frame. The experiment establishes a new source of candidate words for this solver. Extrinsic symbol demapping has prior work in iterative BICM. [Martinez et al.](https://arxiv.org/abs/0805.1327)

The channel control compared 81 outgoing LLRs against direct two-branch probability sums. The evaluator checked the systematic identity block and validated all baseline and labeled words by re-encoding. All evaluated snapshots are codewords by construction. The original trace source and all 12 fixture files matched the archived input hashes. From this directory, build with `g++ -std=c++17 -O3 -march=native -I.. archived-pair.cpp -o pair-bp` and run `python3 compare.py /path/to/archived-fixtures > result.json`. The archive contains the compiled submission 09 trace executable and the `samples` and `holdout-large` directories named in the input manifest. [Aggregate](result.json) · [Worker and source hashes](offhost.log) · [Frozen candidate generation](archived-pair.cpp) · [Selector and evaluator](compare.py) · [Original inputs](../SHA256SUMS)

The [native CPU-matched follow-up](native/RESULT.md) evaluates both refinements on 864 freshly generated frames.
