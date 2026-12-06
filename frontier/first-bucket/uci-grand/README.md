# Paired GRAND and GCD replay for 5G NR UCI

The fixture encodes 64 payload bits with CRC11 into a 128-bit polar mother code. Repetition transmits 144 bits and shortening transmits 112 bits. Both fixtures independently matched srsRAN at the codeword level. The benchmark starts at the shared quantized, deinterleaved mother LLRs from simulated BPSK AWGN. [ETSI TS 138 212 V16.11.0, §§5.1, 5.3.1, 5.4.1 and 6.3.1](https://www.etsi.org/deliver/etsi_ts/138200_138299/138212/16.11.00_60/ts_138212v161100p.pdf)

The joint harness rotates the original UCI hybrid, projected OSD, seeded rescue, five AFF3CT arms and four guessing arms on every frame. The guessing arms are exact-weight GCD, soft-weight GCD with DAI, one-line ORBGRAND, and AFF3CT CRC-SCL4 with soft DAI on CRC erasure. The last arm shares the hybrid's CRC front end and changes its rescue search. ORBGRAND omits shortened bits known to be zero, uses the one-line query order, and returns a parity-valid OSD0 fallback on timeout. GCD arms keep their cheapest parity-valid candidate at timeout. The DAI arm uses the published soft-weight expected pivot-cost rule. The integer ORB-GCD DAI variant remains untested. [GCD and soft DAI, Algorithm 2 and Eq. 17](https://arxiv.org/html/2511.12108v3#S4.SS2) · [ORBGRAND paper](https://arxiv.org/abs/2202.13951) · [Pinned author reference C](https://github.com/kenrduffy/SOGRAND-C/blob/09f1dc3c2f37b142ca21a76c339f36daa91cb905/SOGRAND_mex.c)

Each panel has 12,288 paired frames per fixture with 4,096 frames at each of 1, 2 and 3 dB of payload Eb/N0. Development streams choose per-fixture and per-arm timeouts near the hybrid's CPU, at an upper target, and at a common 440 µs search cutoff for the four guessing arms. A separate evaluator drew the held-out seeds after the sources and the development cutoffs froze. All three CPU panels share observations to expose the speed-accuracy tradeoff. Report measured CPU with any frame-error comparison. The 500 µs outer measurement limit applies across arms. Timers include preprocessing and amortized decoder setup and stop before the independent parity check.

## Run the replay

Linux, GCC with C++20, Python 3.10+ and a pinned AFF3CT v4.7.4 checkout are required. The source revision is `f6aabe7fbbc5e33bcb5ad84b5d268576e8a495f4`. MIPP and StreamPU gitlinks are `9582f844b2b111829d3aa52f97ebd1efcec66ac7` and `305785a8158cc59e64b28f261b201d2112569d2b`. This uses the native Fast-SCL pruning and metrics with a nonsystematic CRC adapter and ordered SIMD hard decisions. Third-party source comes from its pinned upstream checkout. [AFF3CT v4.7.4](https://github.com/aff3ct/aff3ct/releases/tag/v4.7.4)

```sh
git clone --branch v4.7.4 --depth 1 https://github.com/aff3ct/aff3ct.git aff3ct-v4.7.4
git -C aff3ct-v4.7.4 submodule update --init lib/MIPP lib/streampu
git -C aff3ct-v4.7.4/lib/streampu submodule update --init lib/rang lib/json
cmake -S aff3ct-v4.7.4/lib/streampu -B streampu-build -DCMAKE_BUILD_TYPE=Release \
    -DSPU_BENCHMARK=OFF -DSPU_TESTS=OFF -DSPU_STACKTRACE=OFF -DSPU_COLORS=OFF
cmake --build streampu-build --target spu-static-lib -j 2
```

From `uci-grand`, pass the checkout and static library paths, one idle CPU supported by the host, and a fresh output directory. The script verifies the input manifests and runs exhaustive controls before decoding.

```sh
./replay.sh /path/to/aff3ct-v4.7.4 /path/to/streampu-build/lib/libstreampu.a 1 replay-out
```

The replay uses vlad-kit-calibrated timeouts. To compare using locally matched CPU, run `benchmark-hybrid.py ./hybrid - local-repetition.json --calibrate` with the newly built binary pinned to the same CPU. Repeat with `--shortened ../uci-shortened/fixture.py` for shortening. Use these new cutoffs with the desired `--panel`. Replays with process clock limits can return different words on frames near a cutoff. For a transfer test, draw new disjoint evaluator seeds after freezing the two local calibration receipts. The six `result.json` files and the log record aggregate results, CPU, tails, paired discordances and observation hashes. Full per-frame data are available for recomputing the aggregates.
