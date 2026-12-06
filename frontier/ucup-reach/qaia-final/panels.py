"""Bundle the existing labeled panels and run paired complete-case measurements."""

import argparse
import hashlib
import itertools
import json
from pathlib import Path
import resource
import subprocess
import tempfile
import time
import zipfile


FIXTURES = ("samples", "holdout-r12", "holdout-large", "holdout-r23", "holdout-r34-large")


def bundle(root, target, stress):
    with zipfile.ZipFile(target, "x", compression=zipfile.ZIP_DEFLATED, compresslevel=1) as archive:
        for folder in FIXTURES:
            for path in sorted((root / folder).glob("*.in")):
                for source in (path, path.with_suffix(".a")):
                    archive.write(source, source.relative_to(root))
        for source in (stress, stress.with_suffix(".a")):
            archive.write(source, f"stress/{source.name}")


def measure(binary, path, output):
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    start = time.monotonic()
    with path.open("rb") as source, output.open("wb") as stream:
        subprocess.run(["./" + binary], stdin=source, stdout=stream, check=True, timeout=120)
    wall = time.monotonic() - start
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    cpu = after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime
    return {"cpu_s": cpu, "wall_s": wall, "sha256": digest(output)}


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def read_word(line, n):
    compact = line.replace(b" ", b"").strip()
    if len(compact) != n or compact.strip(b"01"):
        raise ValueError(f"invalid {n}-bit line")
    return int(compact, 2)


def compare(path, n_order):
    with path.open("rb") as stream:
        n, k, frames = map(int, stream.readline().split()[:3])
        checks = [read_word(stream.readline(), n) for _ in range(n - k)]
    left, right = ("baseline", "candidate")
    results = {}
    outputs = {}
    for arm in (left, right) if n_order % 2 == 0 else (right, left):
        outputs[arm] = path.with_suffix(f".{arm}")
        results[arm] = measure(arm, path, outputs[arm])
        results[arm].update(fe=0, bits=0)

    paired = {"candidate_only": 0, "baseline_only": 0, "changed": 0}
    seen = 0
    with path.with_suffix(".a").open("rb") as truth, outputs[left].open("rb") as a, outputs[right].open("rb") as b:
        for line_a, line_b, label in itertools.zip_longest(a, b, truth, fillvalue=b""):
            seen += 1
            codeword = read_word(label, n)
            decoded = {left: read_word(line_a, n), right: read_word(line_b, n)}
            wrong = {}
            for arm, word in decoded.items():
                if any((check & word).bit_count() & 1 for check in checks):
                    raise ValueError(f"{path.name} {arm} failed parity")
                wrong[arm] = ((word ^ codeword) >> (n - k)).bit_count()
                results[arm]["bits"] += wrong[arm]
                results[arm]["fe"] += wrong[arm] > 0
            paired["candidate_only"] += wrong[right] == 0 < wrong[left]
            paired["baseline_only"] += wrong[left] == 0 < wrong[right]
            paired["changed"] += decoded[left] != decoded[right]
    if seen != frames:
        raise ValueError(f"{path.name} has {seen} frames, expected {frames}")
    for output in outputs.values():
        output.unlink()
    return dict(n=n, k=k, frames=frames, observation_sha256=digest(path),
                labels_sha256=digest(path.with_suffix(".a")), results=results, paired=paired)


def replay(target, receipt):
    records = {}
    with zipfile.ZipFile(target) as archive, tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        names = [name for name in archive.namelist() if name.endswith(".in")]
        for index, name in enumerate(names):
            labels = name[:-3] + ".a"
            archive.extract(name, root)
            archive.extract(labels, root)
            path = root / name
            records[name] = compare(path, index)
            path.unlink()
            path.with_suffix(".a").unlink()
            receipt.write_text(json.dumps(records, indent=2) + "\n")
            row = records[name]
            print(name, row["frames"], *(f"{name}={row['results'][name]}"
                                         for name in ("baseline", "candidate")), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    pack = modes.add_parser("bundle")
    pack.add_argument("root", type=Path)
    pack.add_argument("target", type=Path)
    pack.add_argument("stress", type=Path)
    run = modes.add_parser("replay")
    run.add_argument("target", type=Path)
    run.add_argument("receipt", type=Path)
    args = parser.parse_args()
    if args.mode == "bundle":
        bundle(args.root, args.target, args.stress)
    else:
        replay(args.target, args.receipt)


if __name__ == "__main__":
    main()
