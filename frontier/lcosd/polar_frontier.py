"""Evaluate the frozen v2 decoder on fresh NR mother-code streams."""
import hashlib
from pathlib import Path
import secrets
import sys

import benchmark
from polar_dev import polar_code

binary, output = (Path(arg).resolve() for arg in sys.argv[1:])
output.mkdir()
code = polar_code()
limits = benchmark.calibration(binary, code, output)
paths = ("benchmark.py", "replay.py", "polar_dev.py", "polar_frontier.py",
         "bp-osd/decode.cpp", "bp-osd/stronger/compare.cpp", "bp-osd/stronger/evaluate.py",
         "bp-osd/stronger/frontier.cpp", "bp-osd/stronger/projected.hpp",
         str(output / "calibration.json"))
benchmark.write(output / "manifest.json",
                {path: hashlib.sha256(Path(path).read_bytes()).hexdigest() for path in paths})
seeds = [secrets.randbits(96) for _ in range(4)]
benchmark.write(output / "seeds.json", seeds)
benchmark.evaluation(binary, code, output, seeds, limits)
