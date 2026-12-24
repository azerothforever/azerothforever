#!/usr/bin/env python3
"""Verify only local model header evidence for the display catalog's positive references."""
import argparse
import collections
import json
from pathlib import Path
import re
import subprocess

from verify_display_catalog import load_catalogs, relationships
from verify_character_catalog import PROBE, ROOT

READABLE = {"m2_md20", "m2_md21", "wmo_v17_prefix", "unknown_header", "invalid_header"}
UNAVAILABLE = {"encrypted_unavailable", "not_found_local", "offline_unavailable", "open_unavailable",
               "size_unavailable", "size_outside_limit", "read_unavailable"}
MAX_FILE = 512 * 1024 * 1024
ROW = re.compile(r"assetFileDataId=(\d+) status=([a-z0-9_]+) size=(\d+) prefix_bytes=(\d+) error=(\d+)")


def parse_headers(output, expected):
    if not 1 <= len(expected) <= 8192 or len(output) > 2 * 1024 * 1024:
        raise ValueError("asset header input/output outside bound")
    lines = output.splitlines()
    if not lines or lines[0] != f"display_asset_headers=true build=71619 requested={len(expected)}":
        raise ValueError("asset header identity/count differs")
    result = {}
    for line in lines[1:]:
        match = ROW.fullmatch(line)
        if not match:
            raise ValueError("malformed asset header row")
        ident, status, size, prefix, error = match.groups()
        ident, size, prefix, error = map(int, (ident, size, prefix, error))
        if ident not in expected or ident in result or not 0 <= prefix <= min(size, 12):
            raise ValueError("unexpected asset identity, duplicate or prefix size")
        if status in READABLE:
            required = {"m2_md20": 240, "m2_md21": 248, "wmo_v17_prefix": 12,
                        "unknown_header": 4, "invalid_header": 1}[status]
            if error or not required <= size <= MAX_FILE or prefix != min(size, 12):
                raise ValueError("inconsistent readable prefix result")
        elif status in UNAVAILABLE:
            if status == "size_outside_limit":
                if error or prefix or 0 < size <= MAX_FILE:
                    raise ValueError("invalid size-limit result")
            elif status in ("open_unavailable", "size_unavailable"):
                if size or prefix or not error:
                    raise ValueError("invalid open/size failure result")
            elif status in ("encrypted_unavailable", "not_found_local", "offline_unavailable"):
                if not error:
                    raise ValueError("missing CASC error code")
            elif not 0 < size <= MAX_FILE:
                raise ValueError("invalid read failure result")
        else:
            raise ValueError("unrecognized asset status")
        result[ident] = status
    if result.keys() != expected:
        raise ValueError("incomplete asset header coverage")
    return result


def references(models, objects):
    return ({file for file, in models.values() if file > 0},
            {file for file, _, _, _ in objects.values() if file > 0})


def direct_status(file, headers):
    return headers[file] if file > 0 else "nonpositive_file_reference"


def display_status(ident, displays, models, headers):
    if ident <= 0:
        return "nonpositive_display_reference"
    if ident not in displays:
        return "display_unresolved_partial"
    model, = displays[ident]
    if not model:
        return "zero_model_reference"
    if model not in models:
        return "model_missing_readable_catalog"
    return direct_status(models[model][0], headers)


def summarize(catalogs, headers):
    displays, models, objects, appearances = catalogs
    relationships(*catalogs)
    npc_files, go_files = references(models, objects)
    if headers.keys() != npc_files | go_files:
        raise ValueError("asset inventory not bound to display catalog")

    def count(ids):
        return dict(collections.Counter(headers[i] for i in ids))

    return dict(requested=len(headers), unique_headers=count(headers),
                model_unique_headers=count(npc_files), gameobject_unique_headers=count(go_files),
                shared_unique_headers=count(npc_files & go_files),
                creature_display_row_headers=dict(collections.Counter(
                    display_status(i, displays, models, headers) for i in displays)),
                appearance_row_headers=dict(collections.Counter(
                    display_status(d, displays, models, headers) for _, d, _ in appearances.values())),
                gameobject_direct_row_headers=dict(collections.Counter(
                    direct_status(f, headers) for f, _, _, _ in objects.values())),
                gameobject_creature_row_headers=dict(collections.Counter(
                    display_status(d, displays, models, headers) for _, _, d, _ in objects.values())),
                header_only=True, not_render_or_visibility_authorization=True)


def load_headers(client, catalogs):
    relationships(*catalogs)
    models, objects = references(catalogs[1], catalogs[2])
    if (len(models), len(objects), len(models & objects)) != (1071, 3224, 254):
        raise ValueError("unexpected 71619 catalog file-reference coverage")
    ids = models | objects
    result = subprocess.run([str(PROBE), str(client), "--display-asset-headers"], cwd=ROOT,
                            input="".join(f"{i}\n" for i in sorted(ids)), text=True, errors="replace",
                            capture_output=True, check=True, timeout=600)
    return parse_headers(result.stdout, ids)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    catalogs = load_catalogs(args.client)
    headers = load_headers(args.client, catalogs)
    print(json.dumps(summarize(catalogs, headers), sort_keys=True))


if __name__ == "__main__":
    main()
