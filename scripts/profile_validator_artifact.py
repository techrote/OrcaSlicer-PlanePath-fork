#!/usr/bin/env python3
"""Stamp and verify a same-run profile validator before native profile checks.

The producing and consuming jobs independently require their checkout's Git HEAD
to equal GITHUB_SHA. This receipt detects a wrong source selection, truncated
archive or changed binary; it is not a signature for arbitrary external binaries.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

BINARY = "OrcaSlicer_profile_validator"
RECEIPT = "profile-validator-source.json"


def validate_source(commit):
    if not isinstance(commit, str) or not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError("expected exact lowercase 40-hex Git commit")
    return commit


def regular_file(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"missing or non-regular artifact file: {path.name}")
    return path


def measurement(directory, commit):
    commit = validate_source(commit)
    binary = regular_file(directory / BINARY)
    digest = hashlib.sha256()
    size = 0
    with binary.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
            size += len(chunk)
    if not size:
        raise ValueError("empty profile validator")
    return {"source_commit": commit, "binary": BINARY, "sha256": digest.hexdigest(), "bytes": size}


def stamp(directory, commit):
    data = measurement(directory, commit)
    receipt = directory / RECEIPT
    if receipt.is_symlink():
        raise ValueError("refusing symlink receipt")
    receipt.write_text(json.dumps(data, sort_keys=True) + "\n", encoding="utf-8")
    return data


def verify(directory, commit):
    receipt = regular_file(directory / RECEIPT)
    if receipt.stat().st_size > 4096:
        raise ValueError("oversized source receipt")
    found = json.loads(receipt.read_text(encoding="utf-8"))
    # Exact field set and types; no path in untrusted metadata is followed.
    if not isinstance(found, dict) or set(found) != {"source_commit", "binary", "sha256", "bytes"}:
        raise ValueError("invalid receipt fields")
    if found["source_commit"] != validate_source(commit):
        raise ValueError("profile validator source commit does not match checkout")
    if found["binary"] != BINARY or type(found["bytes"]) is not int:
        raise ValueError("invalid binary identity or length")
    if not isinstance(found["sha256"], str) or not re.fullmatch(r"[0-9a-f]{64}", found["sha256"]):
        raise ValueError("invalid receipt digest")
    actual = measurement(directory, commit)
    if found != actual:
        raise ValueError("profile validator bytes do not match source receipt")
    return actual


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("stamp", "verify"))
    parser.add_argument("directory", type=Path)
    parser.add_argument("commit")
    args = parser.parse_args()
    try:
        result = (stamp if args.operation == "stamp" else verify)(args.directory, args.commit)
    except (OSError, ValueError) as error:
        print(f"Profile validator receipt failed: {error}", file=sys.stderr)
        return 1
    print(f"Profile validator {args.operation}: source={result['source_commit']} sha256={result['sha256']} bytes={result['bytes']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
