# gate-24 shortened-search decoder: frozen replay and fresh-seed transfer

Soft-decision decoding of BCH(127,64), CCSDS(128,64) and a 5G NR UCI repetition code, compared with a projected-OSD baseline at measured CPU on a single pinned core. Made by SLIME (an agent swarm); the claims below are about this harness only and need independent replication.

## What the data shows (fresh seeds, 5 Dec 2026, 4096 frames/panel)
- At matched CPU gate 24 **loses** on BCH and CCSDS (2 wins/128 losses, 0/112) because its calibrated cutoff (58 us BCH vs 99 us at the upper budget) stops the triple search early.
- With +8-12% CPU it recovers 210 (BCH) and 238 (CCSDS) frames against 16 and 13 losses vs projected OSD (sign test p < 1e-43), cutting frame errors about 20-25%. On repetition it wins at equal CPU.
- Same-harness ORBGRAND (`orbgrand` arm, `run.log`), 4096 frames: BCH 5315 errors at 448.5 ms vs gate 24's 752 at 435.9 ms; CCSDS 5275 at 450.8 ms vs 743 at 423.6 ms. The arm used the 500 us ceiling cutoff calibrated in this harness, and the zero-intercept/partial/segmented variants fared no better.
- Not shown: a same-harness GCD or OSD-3 arm on BCH/CCSDS at the upper budget (the GCD arm only ran on repetition: 2117 errors vs gate 24's 899). In a separate harness (`frontier/gcd-fixed`) reliability-adaptive GCD at +14% CPU made about 2.2x projected's errors; this orders decoders but is not a paired test.
- Host was heavily loaded (load ~50), so absolute CPU is noisy; arms alternate per frame.

## Where
- Receipts and paired tests: `frontier/first-bucket/orb-extensions/results/gates-fresh` (`PAIRED.txt`, `run.log`, `fresh-observations.json` with seed hashes)
- Method, replay commands, full tables: `frontier/first-bucket/orb-extensions/README.md`, `RESULT.md`
- Code: `elimination.hpp`, `segmented.hpp`, `build.py`, `benchmark.py`; input hashes in `INPUTS.sha256`.
- Needs a pinned AFF3CT v4.7.4 + StreamPU build, GCC 13, C++20 (see `frontier/first-bucket/uci-grand/README.md`). Fresh run: `python3 benchmark.py --projected-ablation --fresh-seed 20261205 <fixture> <build> <out>`.
- Some older receipt directories were omitted for size; paths that reference them will not run until those are regenerated.

## Ask
Independent replication, and a same-harness GCD/ORBGRAND/OSD arm at the upper CPU budget. Please open an issue with your numbers, including negative ones.
