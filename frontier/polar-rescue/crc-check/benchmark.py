"""Recheck the fresh CRC panel against larger lists and erasures."""
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).parent / "bp-osd" / "stronger"))
from evaluate import p95, run
from crc_fixture import crc_code

binary, previous, output = (Path(arg).resolve() for arg in sys.argv[1:])
seeds = json.loads((previous / "seeds.json").read_text())["crc11"]
expected = json.loads((previous / "crc11.json").read_text())["matched"]["digests"]
code, frozen = crc_code()
arms = ("projected", "scl4", "scl8", "scl16", "scl32", "scl4_erasure")
samples = {arm: [] for arm in arms}
seen = []
for seed in seeds:
    for i, snr in enumerate((1.0, 2.0)):
        summary, _, metrics = run(binary, code, (seed << 8) | i, snr, 1024, 500_000,
                                  False, frontier=(255_000, *(440_000,) * 5, frozen))
        seen.append(summary["observation_sha256"])
        for arm in arms:
            samples[arm].extend(metrics[arm])
if seen != expected:
    raise ValueError("CRC observations differ")
results = {}
for arm, rows in samples.items():
    results[arm] = {key: sum(row[key] for row in rows) for key in rows[0]}
    if arm == "scl4_erasure":
        for key in ("objective", "bit_errors", "info_errors"):
            results[arm].pop(key)
    times = [r["cpu_ns"] for r in rows]
    results[arm].update(frames=len(rows), p95_cpu_ns=p95(times), max_cpu_ns=max(times),
                        over_budget=sum(value > 500_000 for value in times))
with output.open("x") as stream:
    json.dump(dict(results=results, digests=seen,
                   manifest_sha256=hashlib.sha256(Path("SHA256SUMS").read_bytes()).hexdigest()),
              stream, indent=2)
    stream.write("\n")
