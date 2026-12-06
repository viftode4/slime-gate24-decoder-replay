"""Generate the signed-zero sensitivity arm without editing the frozen source."""
from pathlib import Path
import sys

here = Path(__file__).resolve().parent
destination = Path(sys.argv[1])
adapter = (here / "uci_fast_scl_checked.hpp").read_text()
native_api = "aff3ct::tools::API_polar_dynamic_intra<int, float>"
assert adapter.count(native_api) == 1
adapter = adapter.replace(native_api, "nr_uci::OrderedHardApi")
adapter = adapter.replace("#pragma once", '#pragma once\n#include "ordered_hard_decision.hpp"', 1)
(destination / "uci_fast_scl_ordered.hpp").write_text(adapter)
runner = (here / "upstream.cpp").read_text()
runner = runner.replace('"uci_fast_scl_checked.hpp"', '"uci_fast_scl_ordered.hpp"')
(destination / "upstream-ordered.cpp").write_text(runner)
builder = (here / "build-upstream.sh").read_text().replace("/upstream.cpp", "/upstream-ordered.cpp")
(destination / "build-ordered.sh").write_text(builder)
