# UCup reach with soft trajectory projection

The decoder trace retains confidence on both information and parity coordinates for each of the six trajectories. Starting from each parity-reencoded endpoint, projection greedily flips a systematic generator when it reduces confidence-weighted disagreement with the original full soft endpoint. It takes at most 16 such steps. Each projected starting word remains a codeword. The shortlist uses the prior vote-derived pool of 16 positions and the prior 64-word budget. The final choice uses whole-frame PAM likelihood.

| Starting points and allocation | Public information-bit errors | Generated information-bit errors | Total information-bit errors | Frame errors | Truth reached |
| --- | ---: | ---: | ---: | ---: | ---: |
| Vote only | 5,299 | 1,653 | 6,952 | 332 | 82 |
| Raw endpoints, even | 5,423 | 1,703 | 7,126 | 333 | 75 |
| Raw endpoints, half reserved for vote | 5,410 | 1,699 | 7,109 | 333 | 79 |
| Soft-projected endpoints, even | 5,449 | 1,712 | 7,161 | 332 | 77 |
| Soft-projected endpoints, half reserved for vote | 5,357 | 1,692 | 7,049 | 332 | 81 |

Of the 358 original frame errors on vlad-kit, the transmitted word was within three information flips on 103 frames from the vote, 111 from the vote plus raw endpoints and 121 from the vote plus projected endpoints. The corresponding counts within the common 16-position pool were 88, 90 and 98. The gain from projection was entirely on the public examples. At 64 exact scores, reserving half the shortlist for the vote reached two truths that vote-only repair missed and lost three reached by the vote-only shortlist. It added 97 information-bit errors relative to vote-only repair. The Python projection used 11.38 seconds of process CPU across all frames before shortlist rescoring. Candidate counts match across the shortlisted arms. The CPU cost of projection is additional.

The incoming vote, all baseline reach and error counts and all earlier shortlist results excluding timing matched the prior vlad-kit replay. The code used a 16-step cap and alternate endpoint rotation as an exploratory design choice. No judge submission was made. [Aggregate](soft.json) · [Frozen experiment code](soft-run/repair.py) · [Soft trace source](soft-trace.cpp) · [Source hashes](SOURCE.sha256) · [Earlier trajectory evaluation](TRAJECTORIES.md)
