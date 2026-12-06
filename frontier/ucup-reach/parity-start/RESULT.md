# Parity-compatible QAIA warm starts

Each of the six submission 09 trajectories draws a randomized information vector from the marginals implied by the supplied bit LLRs, re-encodes it, and mixes its bipolar codeword into the original continuous initial spins at weight 0.20. The proposal uses a copy of the replica RNG state. This preserves the original update draws and may correlate the proposal with the original initial jitter. All 50 updates and the final readout are unchanged. The parity proposal is enabled for systematic inputs with an identity parity block.

The paired replay ran on vlad-kit across the same archived 60 cases as the endpoint-selector replay. The panels include 36 public batches, four generated groups and two stress inputs. The two workers ran on the same host and each alternated candidate and baseline order within its workload. The baseline outputs, input hashes and frame and bit counts match the earlier replay in all 60 cases. The parity harness checked every output. A zero-blend build reproduced submission 09 byte-for-byte on the first sample, and all 1,024 small test proposals passed parity.

| Panel | Frames | Baseline FE / bit errors | Warm FE / bit errors | Summed score change |
| --- | ---: | ---: | ---: | ---: |
| Public rate 1/2 | 1,200 | 910 / 27,722 | 906 / 28,461 | −4.04 dB |
| Public rate 2/3 | 1,200 | 945 / 13,156 | 948 / 13,457 | +0.31 dB |
| Public rate 3/4 | 1,200 | 1,123 / 15,332 | 1,119 / 15,350 | −0.20 dB |
| Generated rate 1/2 | 1,080 | 449 / 18,936 | 449 / 18,923 | −0.90 dB |
| Generated large | 240 | 164 / 2,674 | 159 / 2,722 | +0.28 dB |
| Generated rate 2/3 | 300 | 189 / 552 | 193 / 541 | +0.20 dB |
| Generated large rate 3/4 | 600 | 599 / 14,236 | 597 / 14,301 | −0.13 dB |
| Stress | 1,000 | 710 / 21,768 | 720 / 24,154 | −1.91 dB |
| All | 6,820 | 5,089 / 114,376 | 5,091 / 117,909 | −6.38 dB |

Public summed score fell 3.93 dB. The paired frame wins were 168 warm-only and 170 baseline-only (exact two-sided p = 0.957). CPU rose from 158.94 to 162.18 seconds. The uniform 0.20 blend is retired and submission 09 remains the baseline. This was an offline replay.

[Aggregate](summary.json) · [Paired receipt](result.json) · [Verified worker log](offhost.log) · [Controls](control.log)
