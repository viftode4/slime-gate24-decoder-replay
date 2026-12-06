# Exact PAM repair with a cached triple bound

The existing vote-only repair ranks flips within a shared 16-information-position pool. This replay used the same pool on all 520 public and generated observations. It evaluated a 64-word shortlist ordered by single and pair likelihood terms, and separately searched all degree-one through degree-three patterns with an exact branch-and-bound score. The replacement threshold remained one natural log unit.

For each PAM symbol, write the relative cost as the sum of signed weights for flips of the sign bit, the amplitude bit and their XOR. For each of those three coordinates, the XOR of three binary flips equals their sum minus twice the pairwise products plus four times the triple product. The repair reuses the weighted pair intersections. A lower bound for the triple correction is four times the largest negative-only intersection sum among its three pairs. The triple intersection is a subset of each pair intersection, and positive entries can only increase its cost.

| Search arm | Candidates per frame | Public information-bit errors | Generated information-bit errors | Total frame errors | Search CPU, including cache |
| --- | ---: | ---: | ---: | ---: | ---: |
| Rank-sum shortlist | 64 | 5,299 | 1,653 | 332 | 0.732 s |
| Cached pair shortlist | 64 | 5,294 | 1,651 | 331 | 2.121 s |
| Cached exact bound | 136.6 mean | 5,294 | 1,651 | 331 | 1.701 s |
| Direct exhaustive | 696 | 5,294 | 1,651 | 331 | 7.130 s |

The exact bound eliminated 290,908 of 361,920 candidate scores (80.4%). The bounded minimum agreed with direct exhaustive search frame by frame within 1e-8, and exhaustive per-pattern checks on 24 frames covered 16,704 scores. The cached exact search used 76.1% less search CPU than direct exhaustive and 2.32 times as much as rank-sum. All four arms also share 8.93 s of pool selection CPU, plus the cost of the original vote. These timings describe Python offline experiments on vlad-kit.

The 64-word pair shortlist contained the transmitted word on 85 frames versus 82 for rank-sum. Exhaustive search encountered 88 transmitted words. Its selected outputs improved only one frame and seven information bits over rank-sum, so eliminating the shortlist misses in this neighborhood leaves the main contest gap. Public and generated examples were reused from the prior experiment. [Aggregate](interactions.json) · [Bound and replay](interactions.py) · [Source hashes](SOURCE.sha256)

A native Windows Codex satellite produced a separate proof and exhaustive test script on vlad-pc. The larger test invocation exceeded its transport timeout. A bounded native Python control returned successfully on the same laptop with 12,288 exact checks covering signed overlap weights. [Native control source](audit-control.py) · [Native control receipt](native-control.log)
