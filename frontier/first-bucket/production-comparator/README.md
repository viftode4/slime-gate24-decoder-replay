# AFF3CT fast SCL for nonsystematic NR UCI

AFF3CT v4.7.4 exposes native nonsystematic CRC-aided SCL through its NAIVE implementation. The fast factory requires systematic encoding. The fast CRC selector extracts bits from each path's root codeword partial sums, so its native CRC test is for the systematic data coordinates. Calling the stock fast CRC-aided decoder with nonsystematic NR UCI data would test CRC in the wrong domain. [Factory at the pinned revision](https://github.com/aff3ct/aff3ct/blob/f6aabe7fbbc5e33bcb5ad84b5d268576e8a495f4/src/Factory/Module/Decoder/Polar/Decoder_polar.cpp#L168-L193) · [Fast factory](https://github.com/aff3ct/aff3ct/blob/f6aabe7fbbc5e33bcb5ad84b5d268576e8a495f4/src/Factory/Module/Decoder/Polar/Decoder_polar.cpp#L242-L280) · [Systematic CRC callback](https://github.com/aff3ct/aff3ct/blob/f6aabe7fbbc5e33bcb5ad84b5d268576e8a495f4/include/Module/Decoder/Polar/SCL/CRC/Decoder_polar_SCL_fast_CA_sys.hxx#L84-L109)

`uci_fast_scl.hpp` derives from the pinned float in-frame SIMD decoder. It runs the native search and keeps its surviving paths, native path metrics and constituent pruning. For each candidate root codeword, the adapter applies the inverse polar transform and tests the CRC of the increasing-index unfrozen coordinates. The inverse equals the forward transform over GF(2). The adapter precomputes this linear map as one parity mask per CRC syndrome bit. It returns the minimum native-metric valid list word, or flags an erasure and returns the raw best path for callers that inspect it. Codeword path storage is the same one used by the library's codeword output. No change to upstream search code is needed. [Codeword output](https://github.com/aff3ct/aff3ct/blob/f6aabe7fbbc5e33bcb5ad84b5d268576e8a495f4/include/Module/Decoder/Polar/SCL/Decoder_polar_SCL_fast_sys.hxx#L598-L601)

`FastScl::decode_uci` takes a persistent aligned `mipp::vector<float>` of mother-order LLRs. The caller supplies the mother-code frozen mask and the full CRC polynomial including its leading bit. The tested constraint is the ordinary unmasked CRC with zero initialization, as used for this UCI fixture. The adapter handles post-list CRC selection and leaves any recovery on erasure to the caller. The wrapper is specialized to mother words at most 128 bits. The stream harness checks each emitted validity flag against the independently constructed fixture parity matrix. CRC checks use the polar input information sequence. The existing TS 38.212 fixture handles deinterleaving and rate recovery. [ETSI TS 138 212 V16.11.0](https://www.etsi.org/deliver/etsi_ts/138200_138299/138212/16.11.00_60/ts_138212v161100p.pdf)

The stock SIMD path failed a frozen-symbol check on one CRC-valid output during the noisy replay. A separate adapter variant that uses ordered SIMD hard decisions passes that witness and completed a fresh 6,144-frame pilot. [Stock replay](NATIVE-RESULT.md) · [Repaired replay](signed-zero/RESULT.md)

## Minimal build

AFF3CT v4.7.4 resolves to `f6aabe7fbbc5e33bcb5ad84b5d268576e8a495f4`. Its MIPP and StreamPU gitlinks are `9582f844b2b111829d3aa52f97ebd1efcec66ac7` and `305785a8158cc59e64b28f261b201d2112569d2b`. This path needs the header-only MIPP library, the pinned StreamPU library and three AFF3CT source files. [AFF3CT v4.7.4](https://github.com/aff3ct/aff3ct/releases/tag/v4.7.4)

```sh
git clone --branch v4.7.4 --depth 1 https://github.com/aff3ct/aff3ct.git /tmp/aff3ct-v4.7.4
git -C /tmp/aff3ct-v4.7.4 submodule update --init lib/MIPP lib/streampu
git -C /tmp/aff3ct-v4.7.4/lib/streampu submodule update --init lib/rang lib/json
sha256sum -c SOURCE.sha256
sha256sum -c PROTOCOL.sha256
./build.sh /tmp/aff3ct-v4.7.4 /tmp/aff3ct-uci-build
/tmp/aff3ct-uci-build/proof
python3 -B pilot.py /tmp/aff3ct-uci-build/uci_stream /tmp/aff3ct-uci-results
```

The proof compares exhaustive maximum likelihood and the adapted full list on a small CRC-constrained code, then checks noiseless CRC11 UCI decoding and noisy erasure handling. The separately seeded pilot uses the frozen N128/E144 rate-matched fixture and both raw list sizes. Its true frame-error count includes erasures. Payload and codeword bit-error counts are conditional on returned CRC-valid words. Comparative CPU against other arms requires their paired integrated replay.
