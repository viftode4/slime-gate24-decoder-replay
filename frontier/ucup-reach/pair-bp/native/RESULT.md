# Native Gray-PAM endpoint selection at matched CPU

This is an offline reference for candidate reach and runtime. The UCup jury's December 1 clarification forbids BP and min-sum in contest post-processing.

The C++ port re-encodes each min-sum snapshot, scores it under the reconstructed Gray-PAM channel, and replaces the submission 09 vote when the gain exceeds one natural log unit. The scorer matched the archived Python results on all six cases (520 frames) for frame errors, information-bit errors, transmitted-word reach, rescues and regressions.

The new replay used 864 evaluation frames across six freshly generated half-rate matrices. The two operating points were 6.7 dB with information degree 7 and 8.3 dB with degree 8. The scalar arm ran 50 rounds with snapshots at rounds 10, 25 and 50. For each panel, the joint arm used the largest round count on the grid that cost at most 97% of scalar CPU on 32 disjoint calibration frames from a separate matrix and seed. The joint snapshots fell at one fifth, one half and the end of its budget, rounded down. Arms rotated execution order per frame. The first calibration grid had no eligible arm for one 1,944-bit panel, so the grid was extended below 16 rounds. No evaluation errors informed the selection.

| Length | SNR | Joint rounds | Vote FE / bits | Scalar FE / bits | Joint FE / bits | Scalar / joint added CPU |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 648 | 6.7 dB | 16 | 65 / 912 | 40 / 559 | 43 / 650 | 120.3 / 115.7 ms |
| 1,944 | 6.7 dB | 14 | 93 / 1,600 | 50 / 454 | 57 / 883 | 385.8 / 356.4 ms |
| 3,888 | 6.7 dB | 22 | 129 / 1,534 | 90 / 164 | 74 / 345 | 1,090.1 / 1,064.5 ms |
| 648 | 8.3 dB | 16 | 2 / 2 | 0 / 0 | 0 / 0 | 125.8 / 125.1 ms |
| 1,944 | 8.3 dB | 14 | 8 / 8 | 6 / 6 | 6 / 6 | 424.0 / 395.3 ms |
| 3,888 | 8.3 dB | 22 | 14 / 15 | 8 / 10 | 6 / 8 | 1,409.5 / 1,267.9 ms |
| **Total** | | | **311 / 4,071** | **194 / 1,193** | **186 / 1,892** | **3,555.5 / 3,324.9 ms** |

Joint used 6.5% less added CPU. The pooled frame-error comparison was 29 joint-only correct to 21 scalar-only correct (exact two-sided p=0.322). At length 3,888 and 6.7 dB, joint won 18 to 2 on frames and made 181 more bit errors. Scalar made 699 fewer bit errors overall and reduced the vote's bit errors by 70.7%. Its added CPU was 17.8% of the 19.95 s measured for the original vote process. Timings are process CPU on one pinned vlad-kit core. Added CPU includes PAM reconstruction, candidate generation, re-encoding and likelihood selection. Truth comparisons and output accounting are outside the timed interval. These are synthetic systematic codes with one matrix per evaluation panel. This replay measures the two UCup refinements. A judge verdict and comparisons on the standard short-code families remain open.

Build with `g++ -std=c++17 -O3 -march=native -I.. -I../.. native.cpp -o native` and run `python3 run.py /path/to/archived/submission09-trace fixtures` from this directory. The generator needs only the Python standard library. The aggregate records seeds, input hashes, calibration and per-panel measurements. The per-frame archive and all source hashes were verified after transfer. [Aggregate](result.json) · [Per-frame receipts](csv.tar.gz) · [Worker log](offhost.log) · [Python agreement checks](control.log)
