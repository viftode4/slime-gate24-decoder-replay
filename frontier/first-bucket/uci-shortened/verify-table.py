"""Extract and compare the reliability order from a pdftotext -layout specification copy."""

import json
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
ranks = {}
pdf_text = Path(sys.argv[1]).read_text()
for line in pdf_text.splitlines():
    if not re.fullmatch(r"\s*\d+(?:\s+\d+){15}\s*", line):
        continue
    values = list(map(int, line.split()))
    indices = values[::2]
    if indices[0] >= 128 or indices != list(range(indices[0], 1024, 128)):
        continue
    for rank, position in zip(indices, values[1::2], strict=True):
        assert rank not in ranks
        ranks[rank] = position
assert sorted(ranks) == sorted(ranks.values()) == list(range(1024))
order = [ranks[i] for i in range(1024) if ranks[i] < 128]
prior = json.loads((HERE.parent / "uci-rate-matched/reliability128.json").read_text())
assert order == prior
print("1024 complete standard rank-value entries and exact restricted order for N=128")
