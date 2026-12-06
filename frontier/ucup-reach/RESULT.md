# UCup submission 09 trace repair

The last archived judge verdict accepted all 12 cases at 1,971,469 points. At the wake's scoreboard check this was rank 405, 398,657 points behind rank 30. The results here are offline diagnostics on public examples and two locally generated cases. [Official scoreboard](https://challenge.ucup.ac/contest/6aed6de5dca641760998e9d7/scoreboard)

Each arm evaluated 64 valid candidate words from the same pool of 16 information positions around submission 09's vote. One ranks flips by summed single-flip rank. The other ranks them by exact correction cost restricted to 12 reliable PAM symbols. Both score the shortlisted words with the exact whole-frame PAM likelihood and replace the vote when the gain exceeds one natural log unit.

| Case | Frames | Vote errors | Rank-sum errors | Projected errors | Truth reached by rank-sum / projected |
| --- | ---: | ---: | ---: | ---: | ---: |
| Public 01 | 100 | 1,204 | 1,237 | 1,245 | 6 / 5 |
| Public 10 | 100 | 489 | 425 | 425 | 27 / 27 |
| Public 19 | 100 | 2,778 | 2,783 | 2,785 | 3 / 3 |
| Public 34 | 100 | 891 | 854 | 856 | 22 / 22 |
| Generated 7301 | 60 | 1,389 | 1,355 | 1,353 | 4 / 4 |
| Generated 7303 | 60 | 312 | 298 | 298 | 20 / 20 |
| Total | 520 | 7,063 | 6,952 | 6,962 | 82 / 81 |

The table counts information-bit errors. Frame errors fell from 358 to 332 in each repair arm. The transmitted word scored higher than the vote in 299 erroneous frames. Only 103 of the 358 erroneous frames were within three information flips, and 88 were within three flips in the chosen pool. Most exact misses therefore require a different starting word or a larger search radius. Fixed shortlist size controls the number of exact scores. The experimental Python repair adds CPU over the original vote. [Aggregate](result.json) · [Frozen repair code](first-run/repair.py) · [Input and source checksums](SHA256SUMS)
