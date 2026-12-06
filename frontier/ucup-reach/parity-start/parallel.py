"""Reuse the frozen paired evaluator on two disjoint fixture partitions."""

from concurrent.futures import ProcessPoolExecutor, as_completed
import json
import os
from pathlib import Path
import tempfile
import zipfile
import sys

from panels import compare


def work(archive_path, index, name):
    with zipfile.ZipFile(archive_path) as archive, tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        archive.extract(name, root)
        archive.extract(name[:-3] + ".a", root)
        return name, compare(root / name, index)


def main():
    archive_path, receipt = sys.argv[1:3]
    cpus = sorted(os.sched_getaffinity(0))
    with zipfile.ZipFile(archive_path) as archive:
        cases = [(index, row.filename, row.file_size)
                 for index, row in enumerate(archive.infolist()) if row.filename.endswith(".in")]
    ordered = sorted(cases, key=lambda row: row[2], reverse=True)
    records = {}
    out = Path(receipt)
    with ProcessPoolExecutor(max_workers=min(2, len(cpus))) as pool:
        futures = [pool.submit(work, archive_path, index, name) for index, name, _ in ordered]
        for future in as_completed(futures):
            name, record = future.result()
            records[name] = record
            temporary = out.with_suffix(".temporary")
            temporary.write_text(json.dumps(records, indent=2, sort_keys=True) + "\n")
            temporary.replace(out)
            print(name, record["frames"], record["results"], flush=True)


if __name__ == "__main__":
    main()
