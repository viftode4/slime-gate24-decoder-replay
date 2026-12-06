# Shortened 5G NR UCI fixture

This fixture exposes `Fixture.n`, `checks`, `frozen`, `payload_mask` and `batch(seed, snr, frames)` for the rate-matched benchmark's existing `frame_input`. It also exposes the sorted shortened coordinates and `shortened_mask` for direct output verification. The physical channel simulation uses independent real BPSK AWGN on the transmitted sequence. The decoder receives rate-recovered LLRs in mother-code order.

For (A=64), UCI attaches CRC11 and uses (K=75), with no segmentation, input interleaving, or additional polar parity-check bits. With (E=112), §5.3.1 gives (n_1=7), (n_2=10) and (N=128). Since (E<N) and (K/E>7/16), §5.4.1 selects shortening. The temporary frozen set is the last 16 positions under the sub-block permutation (J). The information set is the 75 most reliable remaining positions in Table 5.3.1.2-1 restricted below 128. Transmission takes the first 112 sub-block-permuted coordinates, followed by the triangular coded-bit interleaver. This shortens zero-based mother coordinates 108–111 and 116–127. [ETSI TS 138 212 V16.11.0, §§5.1, 5.3.1, 5.4.1 and 6.3.1](https://www.etsi.org/deliver/etsi_ts/138200_138299/138212/16.11.00_60/ts_138212v161100p.pdf)

The decoder input uses scale 256 and clamps observed coordinates to integer magnitudes at most 4,095. Each shortened coordinate has a fixed positive integer LLR of 524,288. Even the maximum possible disagreement cost of the valid all-zero word is at most (112\times4095=458640). Any shortened flip alone costs at least 524,288. Independently of the metric, each enabled basis vector vanishes on the 16 shortened coordinates, so every word satisfying the polar frozen constraints also vanishes there. The larger finite LLR can reduce the resolution of decoder bounds scaled by the maximum weight. The fixture keeps the same parity-check and mother-word representation across all comparator arms.

The verification re-parsed all 1,024 rank-value pairs directly from the primary PDF. Separately, srsRAN independently matched the information and frozen sets, the receive deinterleaving order and the placement of known-zero LLRs. The CRC, polar transform and transmitted sequence matched exactly for 321 payloads covering the zero word, all 64 single-bit payloads, and 256 fixed-seed random payloads. The existing `frame_input` also verified the formatted header, 64 checks, shortened-bit values and observed LLR limits on another 384 generated frames across 1, 2 and 3 dB. [srsRAN 4G source at 9d2aac7](https://github.com/srsran/srsRAN_4G/tree/9d2aac7dcbc65f3bce8b9f1dd77a6fe631fd477a) · [Verification receipt](verification.log)

```sh
sha256sum -c PROTOCOL.sha256
pdftotext -layout ts_138212v161100p.pdf ts_138212v161100p.txt
python3 -B verify-table.py ts_138212v161100p.txt
./check-srsran.sh /path/to/srsran-4g-at-9d2aac7
```
