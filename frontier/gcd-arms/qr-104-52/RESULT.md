# QR(104,52) port of the gate-24 / GCD benchmark: status 6 Dec 2026

Status: PORTED AND BUILT, GATES CHOSEN, BENCHMARK NOT YET RUN. Blocked on a free slot on the second VPS (vlad-kit).

## What blocked
- `offhost capacity` first said "disk low (1,270,584 KB free), refusing" (needs 1.5 GB), then "2 offhost jobs already running there" (offhost-c8tl, offhost-sweeper-kit-701-1206; not mine, not touched). `offhost run qr104 ...` was refused for that reason at the last try.
- This host has load 170-200, so a local run is slow and its CPU calibration is noisy (projected CPU for the same streams varied 70.9M to 74.4M ns across sweeps). A local run (2048 dev frames per gate point) was started anyway as a fallback: `/tmp/qr104run/bench.log`, output `/tmp/qr104out`. Treat it as noisy.

## Harness edits (scratch copy /tmp/qr104run, originals untouched)
1. `first-bucket/bp-osd/stronger/evaluate.py` and `ranked-gcd/bp-osd/stronger/evaluate.py` (the latter wins on sys.path): `systematic_code` accepted only n in (127,128), k=64. Now `(n, k) in ((127,64),(128,64),(104,52))`.
2. `first-bucket/orb-extensions/benchmark.py`: accept name `qr-104-52` (prefix "qr"); no frozen record exists, so recorded hashes/seeds default to empty (fresh seeds required, `--fresh-seed`), calibration seeds derived from `random.Random("qr-104-52cal")`, gates from new `--gates P Z E` (default 32 27 31). Added `qr-104-52` to the fixture choices.
3. Copied `qr-104-52.json` into `first-bucket/`.
No C++ change: `gate` already handles n<=128 and rows<=64. Gate semantics: gate[0]=32 is the projected arm's fixed value (unused), gate[1], gate[2] are the order-three gates of zero and extended_zero (cost-scaled threshold).

## Commands
Build (about 3 min under load): `cd /tmp/qr104run/first-bucket/orb-extensions && nice python3 build.py /tmp/qr104bin --projected-ablation --gcd`
Benchmark: `python3 benchmark.py qr-104-52 /tmp/qr104bin /tmp/qr104out --projected-ablation --gcd --fresh-seed 20261205 --gates 32 23 23`
Offhost bundle (308 KB, ready): `/tmp/qr104offhost` with `run.sh`; launch with `~/slime/bin/offhost run qr104 /tmp/qr104offhost -- ./run.sh`, then `offhost fetch qr104` (results in `out/`). It needs the dynamically linked `bin/gate` (libstdc++, same Ubuntu 24.04 / GCC 13.3 family as vlad-kit). Not tested on the VPS.
Frames: 8 fresh seeds x 2 SNR (1, 2 dB) x 512 = 8192 per arm per panel (harness protocol), not 4096; edit `protocol.json` seeds count to 4 for 4096.

## Sanity of the code
Generator rows have weight 20 (d=20 for QR 104); 300k random codewords had minimum weight 32; all decoder outputs pass parity (harness asserts valid==1).

## Gate calibration (3 dev streams of 512 per SNR... actually 2 seeds x 2 SNR x 512 = 2048 frames, seeds from Random(777))
Rule used by the original: lowest frame errors among gates whose CPU is within 1% of projected. Frame errors (CPU ns, one run each, noisy):
| gate | projected FE | zero FE (cpu M) | extended_zero FE (cpu M) |
|---|---|---|---|
| 14 | 198 | 162 (96.9) | 161 (94.6) |
| 22 | 198 | 167 (75.8) | 167 (74.1) |
| 23 | 198 | 169 (72.5) | 168 (71.0) |
| 25 | 198 | 179 (69.1) | 178 (67.5) |
| 27 | 198 | 188 (71.5) | 187 (70.0) |
| 31 | 198 | 198 (71.1) | 197 (70.0) |
| 36 | 199 | 201 (69.9) | 201 (67.7) |
Projected CPU 73.8M (72.2M in the gate-23 run, 70.9M in gate-25 run). Chosen gates 32/23/23. Early signal: unlike BCH, the order-three gate gives about 15% fewer frame errors than projected on QR at equal CPU.

## Frame errors per arm at matched/upper panels
Not available yet. Fill from `out/matched/result.json` and `out/upper/result.json` (`aggregate.results[arm].frame_error`) once the run finishes.

## Results (offhost vlad-kit, 2026-12-06 14:51-14:52 UTC, fresh seed 20261205, 8192 frames/arm/panel = 8 seeds x 2 SNR x 512)
Code: extended QR (104,52), d=20 (generator weight 20), qr-104-52.json made by mkqr.py. Gates 32/23/23 from a small noisy dev sweep. Raw log: offhost.log (copy in out/).
Frame errors / summed CPU ns:

| panel | projected | zero | ext. zero | gate16 | gate24 | GCD | ranked GCD | ranked stop | ORBGRAND |
|---|---|---|---|---|---|---|---|---|---|
| matched | 810 / 113.5M | 708 / 116.4M | 706 / 115.4M | 1136 | 754 / 116.9M | 1898 / 113.5M | 2709 / 113.8M | 2229 / 111.9M | 4747 / 125.8M |
| upper | 810 / 122.0M | 708 / 125.7M | 706 / 124.4M | 901 | 681 / 135.7M | 1786 / 132.4M | 2511 / 130.7M | 1781 / 139.8M | 4747 / 134.1M |
| full (440us deadline, CPU not matched) | 810 | 708 | 706 | 576 | 677 / 149.5M | 639 / 2617M | 545 / 3618M | 582 / 398M | 4747 / 3633M |

Reading: the BCH/CCSDS finding transfers to a third family. At matched CPU GCD makes 2.5x gate 24's errors (1898 vs 754) and ranked GCD 3.6x. Differences from BCH/CCSDS: here the simpler zero / extended_zero arms (706-708) beat gate 24 (754) at matched CPU, and gate 24's upper-panel CPU is 11% above projected, so the upper comparison is not CPU-matched. With 10-25x the CPU, ranked GCD gets 545 vs gate 24's 677 (19% fewer errors). No paired tests run. Gates were tuned on 2048 dev frames; single noisy sweep. GCD/ORBGRAND arms are our own implementations.
