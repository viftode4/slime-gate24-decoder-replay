"""Summarize paired QAIA endpoint scores from the full replay receipt."""

from collections import defaultdict
import json
import math
from pathlib import Path
import sys


def combined(rows):
    names = ("baseline", "candidate")
    totals = {
        arm: {key: sum(row["results"][arm][key] for row in rows)
              for key in ("bits", "fe", "cpu_s", "wall_s")}
        for arm in names
    }
    wins, losses = [sum(row["paired"][key] for row in rows)
                    for key in ("candidate_only", "baseline_only")]
    discordant = wins + losses
    p = min(1., 2 * sum(math.comb(discordant, i) for i in range(min(wins, losses) + 1))
            / (1 << discordant))
    for arm in names:
        totals[arm]["sum_db"] = sum(
            -10 * math.log10(max(1.e-10, row["results"][arm]["bits"] / (row["k"] * row["frames"])))
            for row in rows)
        totals[arm]["max_case_wall_s"] = max(row["results"][arm]["wall_s"] for row in rows)
    return {
        "fixtures": len(rows),
        "frames": sum(row["frames"] for row in rows),
        **totals,
        "candidate_only": wins,
        "baseline_only": losses,
        "changed": sum(row["paired"]["changed"] for row in rows),
        "paired_fe_p": p,
    }


def main():
    records = json.loads(Path(sys.argv[1]).read_text())
    groups = defaultdict(list)
    for name, row in records.items():
        n, k = row["n"], row["k"]
        if n == 2 * k:
            rate = "1/2"
        elif 3 * k == 2 * n:
            rate = "2/3"
        elif 4 * k == 3 * n:
            rate = "3/4"
        else:
            rate = f"{k}/{n}"
        panel = name.split("/")[0]
        if "stress" in name:
            panel = "stress"
        elif panel == "samples":
            panel = f"public rate {rate}"
        groups[panel].append(row)
    summary = {panel: combined(rows) for panel, rows in groups.items()}
    summary["all"] = combined(list(records.values()))
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
