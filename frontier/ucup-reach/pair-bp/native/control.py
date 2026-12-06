"""Compare the C++ endpoint scorer against its archived Python results."""

import json
from pathlib import Path
import shutil
import sys
import tempfile

from run import replay


def main():
    archive = Path(sys.argv[1]).resolve()
    reference = json.loads(Path(sys.argv[2]).read_text())
    with tempfile.TemporaryDirectory() as work:
        for case, expected in reference["cases"].items():
            source = archive / case
            path = Path(work) / f"{source.name}.in"
            for suffix in (".in", ".a"):
                shutil.copyfile(source.with_suffix(suffix), path.with_suffix(suffix))
            result = replay(str(archive / "trace"), path, (50,), expected["vote"]["frames"])
            assert result["vote"]["frame_errors"] == expected["vote"]["fe"], case
            assert result["vote"]["bit_errors"] == expected["vote"]["bits"], case
            for index, name in enumerate(("scalar", "joint")):
                new = result["arms"][index]
                old = expected[name]
                mapping = {
                    "frame_errors": "fe", "bit_errors": "bits",
                    "truth_reached_on_failed_votes": "wrong_vote_truth_reached",
                    "rescued_votes": "rescued", "regressed_votes": "regressions",
                }
                for actual, previous in mapping.items():
                    assert new[actual] == old[previous], (case, name, actual, new[actual], old[previous])
            print(case, result["frames"], "FE, bit errors, reach, rescues and regressions match", flush=True)


if __name__ == "__main__":
    main()
