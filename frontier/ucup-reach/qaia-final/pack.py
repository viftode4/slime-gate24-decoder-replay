"""Insert the frozen offline PAM scorer as a single terminal QAIA readout."""

import argparse
import hashlib
from pathlib import Path


BASELINE_SHA256 = "e6c242ea1bba7a1c7d3937c155be4107e4dce3639bd78a21f6d6753e9c7ee10d"
SELECTOR = """
        if (code.identity_parity && code.n % 2 == 0) {
            PamSelector selector(code);
            const vector<double> observations(llr.begin(), llr.end());
            const vector<bool> vote(output.begin(), output.end());
            if (selector.reset(observations, vote)) {
                vector<bool> endpoint(code.n);
                for (const auto &trajectory : final) {
                    for (int i = 0; i < code.k; ++i) endpoint[i] = trajectory[i] < 0.f;
                    selector.consider(endpoint);
                }
                copy(selector.best.begin(), selector.best.end(), output.begin());
            }
        }
"""


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"expected exactly one source anchor {old!r}")
    return source.replace(old, new)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    baseline = args.baseline.read_bytes()
    if hashlib.sha256(baseline).hexdigest() != BASELINE_SHA256:
        raise ValueError("submission 09 source hash mismatch")
    scorer_source = Path(__file__).resolve().parents[1] / "pair-bp" / "native" / "native.cpp"
    scorer = scorer_source.read_text().split("class PamSelector {", 1)[1]
    scorer = "class PamSelector {" + scorer.split("int information_errors", 1)[0].strip()
    scorer = replace_once(scorer, "void reset(", "bool reset(")
    scorer = replace_once(scorer, "            if (abs(recovered - llrs[i]) > .03 + .003 * abs(llrs[i]))\n"
                          '                throw runtime_error("PAM LLR mismatch");',
                          "            if (!isfinite(recovered) || abs(recovered - llrs[i]) > .03 + .003 * abs(llrs[i]))\n"
                          "                return false;")
    scorer = replace_once(scorer, "        best_cost = -1.;", "        best_cost = -1.;\n        return true;")
    source = replace_once(baseline.decode(), "struct Decoder {", scorer + "\n\nstruct Decoder {")
    source = replace_once(source, "\n        return output;\n", SELECTOR + "        return output;\n")
    args.candidate.write_text(source)


if __name__ == "__main__":
    main()
