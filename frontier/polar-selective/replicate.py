"""Repeat the frozen polar test without recalibrating."""
import json
from pathlib import Path
import secrets
import sys

import benchmark

binary, original, output = (Path(arg).resolve() for arg in sys.argv[1:])
freeze = json.loads((original / "freeze.json").read_text())
output.mkdir()
seeds = [secrets.randbits(96) for _ in range(32)]
benchmark.save(output / "seeds.json", seeds)
samples, digests = benchmark.collect(binary, seeds, 1024, freeze["options"], benchmark.polar_code())
before = json.loads((original / "result.json").read_text())["digests"]
if set(digests).intersection(before + freeze["calibration_digests"]):
    raise ValueError("replication reused observations")
data = benchmark.summary(samples)
data["digests"] = digests
data["by_snr"] = {
    str(snr): benchmark.summary({
        arm: [r for batch in range(index, len(digests), 2)
              for r in rows[1024 * batch:1024 * (batch + 1)]]
        for arm, rows in samples.items()})
    for index, snr in enumerate((1.0, 2.0))}
benchmark.save(output / "result.json", data)
