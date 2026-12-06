# Evaluator-owned CRC-free polar comparison

This package compares a frozen selective decoder with conventional, rate-1/SPC accelerated, and small multi-bit SCL4. It uses the 64 most reliable length-128 NR information positions without CRC. Each seed creates 1,024 frames at 1 dB and 1,024 frames at 2 dB on BPSK AWGN. The runner rotates all arms on every frame, validates parity, and measures per-frame process CPU. The output includes discordant pairs, tail CPU and batch digests. Source and gate choices are frozen in the manifest.

On Linux with a C++17 compiler and Python 3, create your own private JSON array of unique unsigned integers. Use 32 seeds for 65,536 frames.

    python3 -c 'import json,secrets; print(json.dumps([secrets.randbits(96) for _ in range(32)]))' > evaluator-seeds.json
    ./run.sh evaluator-seeds.json result.json

The evaluator can keep the seeds private and share the aggregate JSON, CPU model and compiler version. The runner hashes the seed file and writes no raw frames. An optional third argument takes a previous aggregate and requires identical observation digests. Every invocation checks exact objectives against exhaustive enumeration on three small constituent fixtures before executing the paired test. Build and timing use the host's own CPU instruction set. Use same-host CPU totals when comparing arms.
