#!/usr/bin/env python3
"""Check the local WoW Forever client without changing the installation."""

import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import sys

TARGET_BUILD = 71619
PRODUCT = "wowf"


def checked_config(root: Path, key: str) -> str:
    if not re.fullmatch(r"[0-9a-fA-F]{32}", key):
        raise ValueError("invalid CASC configuration key")
    key = key.lower()
    path = root / "Data" / "config" / key[:2] / key[2:4] / key
    content = path.read_bytes()
    if hashlib.md5(content, usedforsecurity=False).hexdigest() != key:
        raise ValueError(f"configuration content hash mismatch: {path.name}")
    return content.decode("utf-8")


def inspect_client(root: Path) -> dict:
    with (root / ".build.info").open(encoding="utf-8-sig", newline="") as stream:
        rows = csv.reader(stream, delimiter="|")
        fields = [name.split("!", 1)[0] for name in next(rows, [])]
        required = {"Product", "Active", "Version", "Build Key", "CDN Key", "Branch"}
        if not required.issubset(fields) or len(fields) != len(set(fields)):
            raise ValueError("invalid .build.info header")
        active = []
        for values in rows:
            if len(values) != len(fields):
                raise ValueError("invalid .build.info row")
            row = dict(zip(fields, values))
            if row["Product"] == PRODUCT and row["Active"] == "1":
                active.append(row)
    if len(active) != 1:
        raise ValueError("expected exactly one active wowf installation")

    row = active[0]
    version = row["Version"]
    match = re.fullmatch(r"1\.60\.1\.(\d+)", version)
    if not match or int(match.group(1)) != TARGET_BUILD:
        raise ValueError(f"client build {version} does not match target 1.60.1.{TARGET_BUILD}")
    executable = root / "_forever_" / "Wow.exe"
    if not executable.is_file() or executable.stat().st_size == 0:
        raise ValueError("missing _forever_/Wow.exe")

    config = checked_config(root, row["Build Key"])
    checked_config(root, row["CDN Key"])
    settings = {}
    for line in config.splitlines():
        key, sep, value = line.partition("=")
        if sep:
            settings[key.strip()] = value.strip()
    if not re.match(rf"WOW-{TARGET_BUILD}patch1\.60\.1(?:_|$)", settings.get("build-name", "")):
        raise ValueError("build configuration disagrees with the manifest")
    for key in ("root", "encoding", "install"):
        if not settings.get(key):
            raise ValueError(f"missing {key} in build configuration")

    data = root / "Data" / "data"
    archives = [file for file in data.glob("data.*") if file.is_file()]
    indexes = [file for file in data.glob("*.idx") if file.is_file()]
    if not archives or not indexes:
        raise ValueError("CASC archives or local indexes are missing")
    return {
        "product": PRODUCT,
        "branch": row["Branch"],
        "version": version,
        "build": TARGET_BUILD,
        "format": "CASC",
        "archive_count": len(archives),
        "index_count": len(indexes),
        "config_hashes_verified": True,
        "protocol_compatibility_verified": False,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path, help="directory containing .build.info")
    args = parser.parse_args()
    try:
        print(json.dumps(inspect_client(args.client), indent=2))
    except (OSError, UnicodeError, ValueError, csv.Error) as exc:
        print(f"Forever client preflight failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
