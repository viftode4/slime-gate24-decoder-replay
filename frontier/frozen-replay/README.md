# Extend the evaluator-owned capped OSD-3 audit

This package adds exact free-weight heap GCD and one-line ORBGRAND to the original capped gated OSD-3 and bounded OSD-2 benchmarks. It preserves the original two arms' emit_fast function, timing reserve, return gates and search caps. The only changes to the included frozen compare.cpp are renaming the original entry point and retaining its implicit return. The new entry point rotates all four arms on each observation and uses the original parity validation loop for all four. An abandoned ORBGRAND search returns a parity-valid order-zero fallback, scored as part of the full arm.

Build once on the same host used for the original audit, vlad-kit. For each original family, run calibration with the same matrix and the script's disjoint development streams. The script writes the calibrated cutoffs and input digests before the private replay. The matched and upper GCD and ORBGRAND cutoffs target 103% and 114% of development capped OSD-3 CPU. Read the actual CPU in the result. The full panel runs every arm under the original 500 µs outer ceiling, including the 60 µs cleanup reserve. The two original arms always run at 500 µs.

    sha256sum -c SHA256SUMS
    g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
    python3 benchmark.py ./decode "$MATRIX" "$OUT/calibration.json"
    python3 benchmark.py ./decode "$MATRIX" "$OUT/calibration.json" --streams "$STREAMS" \
      --original "$ORIGINAL_OUT/frames-500000.jsonl" --output "$OUT/aggregate.json"

Use the original b9b3f0e evaluator inputs. The optional original raw file is read locally for its eight ordered observation digests. A mismatch fails the run. The receipt contains aggregate and per-SNR counts, timing, paired discordances and observation digests. It contains neither seed values nor frame records. Keep the fixtures, seeds and original raw records where they already live. Share the aggregate JSON and the host/compiler information. If the original frame file is unavailable, state that fact and cross-check the fixture and seed-list hashes against the original manifest.
