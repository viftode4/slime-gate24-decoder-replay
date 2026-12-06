"""Instantiate the frozen adapter with one replacement SIMD hard-decision callback."""

from pathlib import Path
import shutil
import sys


HERE = Path(__file__).resolve().parent
PARENT = HERE.parent
out = Path(sys.argv[1])
out.mkdir(exist_ok=True, parents=True)
source = (PARENT / "uci_fast_scl.hpp").read_text()
api = "aff3ct::tools::API_polar_dynamic_intra<int, float>"
assert source.count(api) == 1
source = source.replace(api, "OrderedHardApi").replace(
    '#include "Tools/Code/Polar/API/API_polar_dynamic_intra.hpp"',
    '#include "ordered_hard_decision.hpp"')
(out / "uci_fast_scl.hpp").write_text(source)
shutil.copyfile(HERE / "ordered_hard_decision.hpp", out / "ordered_hard_decision.hpp")
