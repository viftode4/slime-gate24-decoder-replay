"""A Hamming (7,4) control where one-column completion precedes exact guessing."""

import csv
from pathlib import Path
import subprocess
import sys

binary = str(Path(sys.argv[1]).resolve())
data = "\n".join((
    "7 3 2 500000 78 1",
    "55 66 78",
    "0 -1 20 20 20 20 20 20",
    "0 1 20 20 20 20 20 20",
))
result = subprocess.run([binary, "255000", "440000", "440000"], input=data + "\n",
                        text=True, capture_output=True, check=True)
rows = list(csv.DictReader(result.stdout.splitlines()))
assert len(rows) == 6 and all(row["valid"] == "1" and row["frame_error"] == "0" for row in rows)
first = {row["arm"]: row for row in rows[:3]}
assert first["sygrand"]["objective"] == first["orbgrand"]["objective"] == "1"
assert first["sygrand"]["work"] == "1" and first["orbgrand"]["work"] == "2"
assert all(row["work"] == row["objective"] == "0" for row in rows[3:])
print("Hamming control passed: SyGRAND completes at query 1; ORBGRAND first exact hit at query 2.")
