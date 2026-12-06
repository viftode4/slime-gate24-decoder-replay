"""Replay v2's matched observations with a batched rank-sum control."""
import json
from pathlib import Path
import sys

import benchmark

binary, previous, output = (Path(arg).resolve() for arg in sys.argv[1:])
seeds = json.loads((previous / "seeds.json").read_text())
benchmark.ARMS += ("batched_rank",)
output.mkdir()
for matrix in benchmark.MATRICES:
    name = Path(matrix).stem
    code = benchmark.systematic_code(Path(matrix))
    with (previous / name / "calibration.json").open() as source:
        limits = json.load(source)["limits"]["matched"]
    samples = {arm: [] for arm in benchmark.ARMS}
    with (output / f"{name}-frames.jsonl").open('x') as raw:
        for summary, _, metrics in benchmark.batches(binary, code, seeds[matrix], 256,
                                                     (*limits, 255_000)):
            print(json.dumps(dict(summary=summary, per_frame=metrics)), file=raw)
            for arm, rows in metrics.items():
                samples[arm].extend(rows)
    benchmark.write(output / f"{name}.json", benchmark.aggregate(samples))
