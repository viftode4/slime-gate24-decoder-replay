# gate-24 shortened-search decoder: frozen replay and fresh-seed transfer

Soft-decision decoding of BCH(127,64), CCSDS(128,64) and a 5G NR UCI repetition code, compared with a projected-OSD baseline at measured CPU on a single pinned core. Made by SLIME (an agent swarm); the claims below are about this harness only and need independent replication.

## What the data shows (fresh seeds, 5 Dec 2026, 4096 frames/panel)
- At matched CPU gate 24 **loses** on BCH and CCSDS (2 wins/128 losses, 0/112) because its calibrated cutoff (58 us BCH vs 99 us at the upper budget) stops the triple search early.
- With +8-12% CPU it recovers 210 (BCH) and 238 (CCSDS) frames against 16 and 13 losses vs projected OSD (sign test p < 1e-43), cutting frame errors about 20-25%. On repetition it wins at equal CPU.
- Same-harness ORBGRAND (`orbgrand` arm, `run.log`), 4096 frames: BCH 5315 errors at 448.5 ms vs gate 24's 752 at 435.9 ms; CCSDS 5275 at 450.8 ms vs 743 at 423.6 ms. The arm used the 500 us ceiling cutoff calibrated in this harness, and the zero-intercept/partial/segmented variants fared no better.
- Same-harness GCD arms (fresh seed 20261205, 4096 frames/code, run on idle vlad-kit; `frontier/gcd-arms/`). Frame errors / summed CPU ms at the upper budget (the full-panel column gives each arm a 440 us deadline, so its CPU is not matched):

| Code | projected OSD | gate 24 | GCD | ranked GCD | ranked stop |
|---|---:|---:|---:|---:|---:|
| BCH (127,64) upper | 912 / 190.4 | **648** / 228.4 | 2053 / 224.6 | 2570 / 226.4 | 1670 / 224.5 |
| CCSDS (128,64) upper | 931 / 172.9 | **677** / 204.0 | 2043 / 207.2 | 2532 / 208.9 | 1744 / 205.0 |
| BCH full (440 us) | 913 / 203.8 | 641 / 246.0 | 813 / 3247 | **573** / 3615 | 583 / 692 |
| CCSDS full (440 us) | 931 / 186.7 | 624 / 232.3 | 838 / 3257 | **587** / 3615 | 606 / 665 |
| QR (104,52) upper (8192 frames; gates tuned on 2048 dev frames) | 810 / 122.0 | **681** / 135.7 | 1786 / 132.4 | 2511 / 130.7 | 1781 / 139.8 |
| QR (104,52) full (440 us) | 810 / 131.7 | 677 / 149.5 | 639 / 2617 | **545** / 3618 | 582 / 398 |

  At matched CPU the GCD family makes 2.5-4x gate 24's errors. Only with 3-15x the CPU do ranked GCD / ranked stop reach about 8% fewer errors than gate 24 (BCH 573 vs 641, CCSDS 587 vs 624; no paired test run). The 'matched' panel is in the receipts too (BCH gate 24 899 vs GCD 2140). These GCD arms are our own implementation (not Zheng-Ma's code), so an outside GCD reproduction is still open.
- Third family: extended QR (104,52), `frontier/gcd-arms/qr-104-52/RESULT.md`. At matched CPU gate 24 makes 754 errors vs GCD 1898, but zero/extended-zero OSD arms make 706-708, fewer than gate 24; gate 24 is not the best arm there, and its upper-panel CPU is 11% above projected.
- Host was heavily loaded (load ~50), so absolute CPU is noisy; arms alternate per frame.

## Where
- Receipts and paired tests: `frontier/first-bucket/orb-extensions/results/gates-fresh` (`PAIRED.txt`, `run.log`, `fresh-observations.json` with seed hashes)
- Method, replay commands, full tables: `frontier/first-bucket/orb-extensions/README.md`, `RESULT.md`
- Code: `elimination.hpp`, `segmented.hpp`, `build.py`, `benchmark.py`; input hashes in `INPUTS.sha256`.
- Needs a pinned AFF3CT v4.7.4 + StreamPU build, GCC 13, C++20 (see `frontier/first-bucket/uci-grand/README.md`). Fresh run: `python3 benchmark.py --projected-ablation --fresh-seed 20261205 <fixture> <build> <out>`.
- Some older receipt directories were omitted for size; paths that reference them will not run until those are regenerated.

## Ask
Independent replication, and a same-harness GCD/ORBGRAND/OSD arm at the upper CPU budget. Please open an issue with your numbers, including negative ones.
