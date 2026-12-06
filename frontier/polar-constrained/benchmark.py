"""Paired replay and fresh replication for dynamically frozen CRC11 and seeded rescue."""
import hashlib
import itertools
import json
import math
from pathlib import Path
import secrets
import sys

sys.path.insert(0, str(Path(__file__).parent / "bp-osd" / "stronger"))
from evaluate import p95, run
from crc_fixture import crc_code, polar_transform
from polar_dev import polar_code

LIMITS = (255_000, *(440_000,) * 7, 28_000, 40_000)
ARMS = ("projected", "scl2", "scl4", "rescue", "seeded", "crc4", "crc8", "crc16",
        "projected28", "projected40")


def exact_controls(binary):
    # Four unconstrained inputs. Two dependent inputs, one with a dependency
    # on the other, exercise constrained repetition and path duplication.
    n = 8
    equations = ((0,), (2,), (1, 3, 5), (4, 5, 7))
    checks = [sum(1 << x for x in range(n) if sum((x & i) == i for i in row) % 2)
              for row in equations]
    generator = []
    for position in (1, 3, 4, 6):
        word = 1 << position
        word |= ((word & 0x0a).bit_count() & 1) << 5
        word |= ((word & 0x30).bit_count() & 1) << 7
        generator.append(polar_transform(word, n))
    code = n, checks, generator, 0
    words = [0]
    for move in generator:
        words += [word ^ move for word in words]
    assert len(set(words)) == 16
    assert all(not ((word & row).bit_count() & 1) for row in checks for word in words)
    # The existing generator computes the objective anew by exhaustive enumeration.
    # Bounded projected search with four free positions is not an exhaustive arm.
    return [
        run(binary, code, seed, snr, 128, 500_000, True,
            frontier=(*LIMITS, 2, 0, 60_000))[0]["observation_sha256"]
        for seed, snr in itertools.product((900501, 900502), (0.0, 2.0))
    ]


def panels(binary, code, frozen, seeds, frames, gate, extra):
    for seed, (index, snr) in itertools.product(seeds, enumerate((1.0, 2.0))):
        yield run(binary, code, (seed << 8) | index, snr, frames, 500_000, False,
                  frontier=(*LIMITS, frozen, gate, extra))


def aggregate(batches):
    samples = {arm: [] for arm in ARMS}
    digests = []
    for summary, _, metrics in batches:
        digests.append(summary["observation_sha256"])
        for arm in ARMS:
            samples[arm].extend(metrics[arm])
    results = {}
    for arm, rows in samples.items():
        times = [r["cpu_ns"] for r in rows]
        results[arm] = {key: sum(row[key] for row in rows) for key in rows[0]}
        results[arm].update(frames=len(rows), p95_cpu_ns=p95(times), max_cpu_ns=max(times),
                            over_budget=sum(value > 500_000 for value in times))
    timed_list_differences = 0
    for seeded, scl2 in zip(samples["seeded"], samples["scl2"], strict=True):
        if seeded["objective"] > scl2["objective"]:
            if seeded["list_complete"] and scl2["list_complete"]:
                raise ValueError("completed seeded list discarded a better list incumbent")
            timed_list_differences += 1
    paired = {}
    for left, right in (("seeded", "rescue"), ("seeded", "scl4"), ("projected", "crc4"),
                        ("projected", "crc8"), ("projected", "crc16"),
                        ("projected28", "crc4"), ("projected40", "crc4"),
                        ("projected40", "crc8")):
        wins = losses = 0
        for candidate, baseline in zip(samples[left], samples[right], strict=True):
            diff = baseline["frame_error"] - candidate["frame_error"]
            wins += diff == 1
            losses += diff == -1
        total = wins + losses
        p = min(1.0, 2 * sum(math.comb(total, i) for i in range(min(wins, losses) + 1))
                / (1 << total))
        paired[f"{left}/{right}"] = dict(left_only=wins, right_only=losses, p=p)
    return dict(results=results, digests=digests, paired=paired,
                seeded_worse_with_incomplete_list=timed_list_differences)


def main():
    binary, previous, output = (Path(arg).resolve() for arg in sys.argv[1:])
    old_seeds = json.loads((previous / "seeds.json").read_text())
    manifest = hashlib.sha256(Path("SHA256SUMS").read_bytes()).hexdigest()
    controls = exact_controls(binary)
    fresh = {name: [secrets.randbits(96) for _ in range(4)] for name in old_seeds}
    results = {}
    for name, (code, frozen), gate, extra in [
        ("mother", (polar_code(), 64), 24, 60_000),
        ("crc11", crc_code(), 40, 16_000),
    ]:
        replay = aggregate(panels(binary, code, frozen, old_seeds[name], 1024, gate, extra))
        expected = json.loads((previous / f"{name}.json").read_text())["matched"]["digests"]
        if replay["digests"] != expected:
            raise ValueError(f"{name} observations differ")
        replication = aggregate(panels(binary, code, frozen, fresh[name], 1024, gate, extra))
        if set(replication["digests"]) & set(expected) or len(set(replication["digests"])) != 8:
            raise ValueError("fresh replication reused observations")
        results[name] = dict(replay=replay, fresh=replication)
    with output.open("x") as stream:
        json.dump(dict(results=results, manifest_sha256=manifest, fresh_seeds=fresh,
                       exact_control_digests=controls), stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    main()
