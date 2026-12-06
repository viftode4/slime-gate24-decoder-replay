# One-shot Gray-PAM selection from QAIA endpoints

The archived UCup jury clarification and problem statement exclude BP, min-sum and iterative post-processing. This candidate runs the existing submission 09 QAIA trajectories. At their end it parity-encodes each terminal information vector and scores those six codewords alongside the vote using the reconstructed Gray-PAM likelihood. It emits the best endpoint only if it improves the vote's score by more than one natural log unit. The original vote also remains the output when the parity block or supplied LLRs prevent reconstruction. [Contest statement](https://challenge.ucup.ac/p/UC26WC1?tid=6aed6de5dca641760998e9d7)

The portable C++17(O2) baseline and candidate were compiled from the archived submission 09 source and the generated patch on vlad-kit. Each pair used one pinned EPYC process core and alternated arm order across fixtures. The 120-second timeout applied to each complete process, matching the stated per-case allowance. The replay validates the output count and parity of every emitted word, and uses the first K bits for scoring. Summed dB applies the public scoring formula to these offline files. Score projection onto hidden cases requires those cases.

| Panel | Frames | Baseline FE / bit errors | Selector FE / bit errors | Baseline / selector CPU | Score change |
| --- | ---: | ---: | ---: | ---: | ---: |
| public rate 1/2 | 1,200 | 910 / 27,722 | 898 / 28,483 | 26.65 / 26.85 s | -0.32 dB |
| public rate 2/3 | 1,200 | 945 / 13,156 | 893 / 13,693 | 27.93 / 28.93 s | +1.37 dB |
| public rate 3/4 | 1,200 | 1,123 / 15,332 | 1,108 / 15,431 | 14.28 / 14.92 s | +0.04 dB |
| holdout-r12 | 1,080 | 449 / 18,936 | 428 / 19,665 | 14.92 / 15.02 s | +3.41 dB |
| holdout-large | 240 | 164 / 2,674 | 156 / 2,860 | 11.43 / 11.95 s | +0.15 dB |
| holdout-r23 | 300 | 189 / 552 | 170 / 484 | 10.33 / 10.52 s | +2.08 dB |
| holdout-r34-large | 600 | 599 / 14,236 | 598 / 14,604 | 15.41 / 15.51 s | -0.53 dB |
| stress | 1,000 | 710 / 21,768 | 695 / 22,197 | 37.72 / 37.46 s | -0.14 dB |
| all | 6,820 | 5,089 / 114,376 | 4,946 / 117,417 | 158.65 / 161.16 s | +6.08 dB |
 
The terminal receipt had exit 0. Across 6,820 frames all 13,640 outputs passed parity. The selector won 152 to 9 on discordant frame outcomes. It made 3,041 more bit errors, while the sum of per-case BER scores improved by 6.08 dB across this suite and 1.09 dB on the 36 public batches. Candidate CPU increased 1.58%. The slowest candidate case took 26.63 seconds of wall time for the 500-frame half-rate stress input. Both stress inputs used fewer than 27 seconds and yielded a combined score difference of −0.14 dB. The rate-2/3 generated holdouts are the only group that improved both the summed score and the total information-bit errors. This run stayed offline. [Paired receipt](result.json) · [Aggregate](summary.json) · [Verified worker log](offhost.log)
 
To reconstruct the candidate and replay the recorded fixtures, run from this directory. The UCup resident archive root contains `submission-09-parity-power.cpp`, the samples and the holdout directories. The two stress fixtures are `holdout-r34-large/stress.in` and the archived `ucup-05-runtime.in` with its answer file.

```sh
python3 pack.py /path/to/ucup/submission-09-parity-power.cpp candidate.cpp
g++ -std=c++17 -O2 /path/to/ucup/submission-09-parity-power.cpp -o baseline
g++ -std=c++17 -O2 candidate.cpp -o candidate
python3 panels.py bundle /path/to/ucup fixtures.zip /path/to/ucup-05-runtime.in
python3 panels.py replay fixtures.zip result.json
python3 summary.py result.json > summary.json
```
