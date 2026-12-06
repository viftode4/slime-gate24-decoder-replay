# Ordered SIMD hard decisions in the AFF3CT UCI adapter

The exact N128/E144 input batch that exposed the stock callback's frozen-symbol failure completed after replacing the SIMD hard-decision predicate with ordered `LLR < 0`. Both L4 and L8 completed all 512 frames and every returned CRC-valid output also passed the full fixture parity matrix. The adapter retains the pinned AFF3CT search, list pruning and metrics. The change is confined to the hard-decision callback, which now uses the same predicate as the native SPC parity calculation. [Stock callback result](../NATIVE-RESULT.md)

The repaired adapter passed 512 exhaustive controls, 256 noiseless and 512 noisy N64 CRC11 decodes, and the 512-frame noiseless N128/E144 replay. A distinct frozen set of four evaluator-drawn 96-bit seeds yielded 6,144 unique noisy N128/E144 observations at 1, 2 and 3 dB on vlad-kit CPU 0.

| List | Frame errors | Erasures | Payload errors on returned words | Codeword errors on returned words | Total CPU (ms) | p95 (µs) | Max (µs) |
|---|---:|---:|---:|---:|---:|---:|---:|
| 4 | 1,721 | 1,716 | 152 | 128 | 72.902 | 15.541 | 91.462 |
| 8 | 1,328 | 1,324 | 100 | 96 | 133.859 | 28.901 | 154.542 |

Frame errors include erasures. All returned words passed the full parity check. No measurement exceeded 500 µs. The standalone run checks the two library arms on the same observations and does not include projected OSD. Output digests matched their terminal receipt and counts, CPU and tails were recomputed from per-frame records. [Terminal log](offhost.log) · [Aggregate and per-SNR results](receipt/result.json)

To replay after checking `PROTOCOL.sha256`, run these commands from the parent `production-comparator` directory. The pinned checkout and dependency setup is in the parent README.

```sh
work=$(mktemp -d ../.uci-ordered-XXXXXX)
python3 -B signed-zero/derive.py "$work"
cp build.sh proof.cpp uci_stream.cpp pilot.py "$work"
cp signed-zero/protocol.json "$work"
"$work/build.sh" /tmp/aff3ct-v4.7.4 /tmp/aff3ct-uci-ordered-build
/tmp/aff3ct-uci-ordered-build/proof
python3 -B "$work/pilot.py" /tmp/aff3ct-uci-ordered-build/uci_stream /tmp/aff3ct-uci-ordered-results
```
