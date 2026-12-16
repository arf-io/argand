#!/usr/bin/env python3
"""Check that each native SDK archive identifies the requested Git commit."""

import argparse
import json
from pathlib import Path
import tarfile


def check(archive, commit):
    prefix = archive.name.removesuffix(".tar.gz")
    with tarfile.open(archive, "r:gz") as package:
        record = package.extractfile(f"{prefix}/SOURCE-COMMIT.txt").read()
        info = json.load(package.extractfile(f"{prefix}/BUILD-INFO.json"))
    if record.decode("ascii").splitlines() != [commit] or info["source_commit"] != commit:
        raise ValueError(f"{archive.name} does not identify commit {commit}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("commit")
    parser.add_argument("archives", nargs="+", type=Path)
    args = parser.parse_args()
    for archive in args.archives:
        check(archive, args.commit)
