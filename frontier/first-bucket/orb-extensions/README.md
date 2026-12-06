# Partial elimination and generalized segmentation on frozen decoder panels

The benchmark adds four comparators to the frozen BCH and CCSDS gate31 harness and the 5G NR UCI repetition and shortening harness. The source transformations in `build.py` leave the frozen originals intact.

- `partial` implements Wan and Zhang’s least-reliable-prefix elimination and resumes ORBGRAND only for corrections with a higher maximum rank. Its sequence uses the UCI reference’s one-line intercept. It computes the minimum in the first consistent prefix with an affine-space enumeration and keeps the best prefix word if the clock expires. [Wan and Zhang, §III](https://arxiv.org/html/2602.01174v1#S3)
- `segmented` uses up to four balanced segments. `segmented8` uses up to eight. Both preserve the global one-line ORB objective.
- `segment_local8` uses up to eight balanced segments and the paper’s zero-intercept local ranks. The three segmented arms use the projected parity constraints of the paper’s tree structure and a suffix dynamic program for constrained rank enumeration. Their deterministic row selection and rank-bucket enumeration are serial CPU implementations of the projected search. The paper describes a random full row transform, Hamming-weight generator and 2D Landslide. Within-rank ties may yield different valid codewords. [Rapp et al., §III](https://arxiv.org/html/2607.12147v1#S3)

The frozen development streams calibrate each timed arm against the measured aggregate CPU of the gate31 decoder or UCI hybrid. The three panels target the same development CPU, 15% above it, and a 440 µs internal time limit for the guessing arms. Each decoder processes the same observations and each frame rotates the arm order. Matrix setup is amortized across the batch. Timing includes decoding and its own parity checks. The harness independently validates the output after stopping the clock. The previously frozen evaluator observations are replayed by hash. All trials use the 500 µs outer breach threshold.

## Replay

Use GCC with C++20 and the pinned AFF3CT/StreamPU build documented in [the UCI replay](../uci-grand/README.md).

```bash
g++ -std=c++20 -O3 -march=native elimination-controls.cpp -o /tmp/orb-controls
/tmp/orb-controls
python3 build.py /tmp/orb-build --aff /path/to/aff3ct-v4.7.4 --library /path/to/libstreampu.a
for fixture in bch-127-64 ccsds-128-64 repetition shortened; do
    taskset -c 2 python3 benchmark.py "$fixture" /tmp/orb-build "/tmp/orb-$fixture"
done
taskset -c 2 python3 benchmark.py shortened /tmp/orb-build /tmp/orb-shortened-projected --projected-reference
```

For the soft local-constraint OSD control, build a UCI binary with the two extra arms and lock the same shortening reference.

```bash
python3 build.py /tmp/lcosd-build --soft-lcosd --aff /path/to/aff3ct-v4.7.4 --library /path/to/libstreampu.a
taskset -c 2 python3 benchmark.py shortened /tmp/lcosd-build /tmp/lcosd-shortening --projected-reference --soft-lcosd
```

`lc2` and `lc4` use the existing Liang–Ma soft DAI port with two and four dependent coordinates in the trellis. They use the shortening fixture's zero-weight view of fixed-zero coordinates and its per-frame most reliable basis. [Liang and Ma](https://arxiv.org/abs/2401.16709)

Run the shortening search ablation with the same LC-OSD controls and the standalone projected CPU target.

```bash
python3 build.py /tmp/gate-build --projected-ablation --aff /path/to/aff3ct-v4.7.4 --library /path/to/libstreampu.a
taskset -c 2 python3 benchmark.py shortened /tmp/gate-build /tmp/shortening-gates --projected-ablation
python3 shortening-reach.py results/shortened-projected/matched/frames.jsonl.gz
```

`gate16` and `gate24` lower the required order-two channel cost for opening the triple search. `gate24_short` uses gate 24 and halves the triple allowance to 16 µs. The order-zero gate, projected triple enumerator and full parity validation are common to these arms and standalone projected.

Choose a CPU supported by the replay host. The shortening command with `--projected-reference` calibrates the eight timed arms against standalone projected decoding and retains the hybrid in the comparison. The benchmark writes its development cutoffs, hashes, per-SNR and aggregate statistics, and compressed frame records. The gates remain 32/27/31 on BCH and 32/29/31 on CCSDS. See the [original gate31 replay](../independent/RESULT.md) for matrix provenance and the original evaluator results. Clock cutoffs are calibrated locally because equal time limits do not imply equal spent CPU. Results against previously viewed evaluator streams are comparisons on those fixtures. A fresh transfer study needs independently drawn seeds and matching observation hashes in the benchmark input receipts.
