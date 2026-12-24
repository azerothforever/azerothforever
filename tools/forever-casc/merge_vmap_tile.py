#!/usr/bin/env python3
"""Merge only the verified 71619 raw collision samples for map 0 tile (32,48)."""

import argparse
import json
from pathlib import Path
import shutil
import struct
import sys

from verify_vmap_mixed import read_raw
from verify_vmap_tile import require


TILE = (0, 32, 48)
BASE = Path(__file__).resolve().parents[2] / "build-forever-casc" / "verification"
SYNTHETIC_BASE = 0x80000000
# Directory, expected real placement count, expected original WMO parent IDs.
SOURCES = (
    ("m2-tile", 454, ()),
    ("wmo-single", 2, (10463, 12750)),
    ("wmo-liquid", 1, (10544,)),
    ("wmo-combined", 3, (10228,)),
    ("wmo-multigroup", 65, (71448,)),
    ("wmo-root-111538", 77, (71446,)),
    ("wmo-root-7556033-retry", 81, (10286,)),
    ("wmo-complex", 3786, (10047,)),
)


def allocate_ids(reserved, keys):
    """Stable isolated-tile IDs. A future map-wide registry must reserve across tiles."""
    keys = list(keys)
    require(len(set(keys)) == len(keys), "duplicate embedded source identity")
    allocated = {}
    next_id = SYNTHETIC_BASE
    for key in sorted(keys):
        while next_id in reserved:
            next_id += 1
        require(next_id <= 0xFFFFFFFF, "exhausted isolated placement IDs")
        allocated[key] = next_id
        next_id += 1
    return allocated


def same_bytes(first, second):
    if first.stat().st_size != second.stat().st_size:
        return False
    with first.open("rb") as left, second.open("rb") as right:
        while True:
            a, b = left.read(1024 * 1024), right.read(1024 * 1024)
            if a != b:
                return False
            if not a:
                return True


def register_model(models, name, flags, path):
    if name in models:
        previous_flags, previous_path = models[name]
        require(previous_flags == flags and same_bytes(previous_path, path),
                f"different raw model with same FileDataID: {name}")
    else:
        models[name] = flags, path


def prepare(base):
    originals, embedded, models = {}, {}, {}
    for source, expected_count, expected_parents in SOURCES:
        directory = base / source
        require(directory.resolve(strict=True).parent == base, "source outside verification directory")
        require((directory / "dir_bin").resolve(strict=True).parent == directory, "external dir_bin")
        tile, placements, kinds = read_raw(directory)
        require(tile == TILE and len(placements) == expected_count, f"unexpected source tile/count: {source}")
        parents = tuple(sorted(uid for uid, (fields, _, _) in placements.items() if fields[0] == 4))
        require(parents == expected_parents, f"unexpected parents: {source}")
        for name, flags in kinds.items():
            path = directory / name
            require(path.resolve(strict=True).parent == directory, "model outside source directory")
            require(path.is_file(), "missing raw model")
            register_model(models, name, flags, path)
        for uid, placement in placements.items():
            fields, name, bounds = placement
            if fields[0] == 4 or not parents:
                require(uid not in originals, f"duplicate original ID: {uid}")
                originals[uid] = placement
            else:
                require(len(parents) == 1 and SYNTHETIC_BASE <= uid <= SYNTHETIC_BASE + 0xFFFF,
                        f"unexpected synthetic placement: {source}")
                key = (parents[0], uid-SYNTHETIC_BASE)
                require(key not in embedded, f"duplicate embedded identity: {key}")
                embedded[key] = placement
    require(len(originals) == 462 and len(embedded) == 4007, "unexpected complete tile coverage")
    registry = allocate_ids(originals, embedded)
    merged = dict(originals)
    for key, uid in registry.items():
        fields, name, bounds = embedded[key]
        merged[uid] = (fields[:2] + (uid,) + fields[3:], name, bounds)
    require(len(merged) == 4469, "incomplete merged instances")
    return merged, registry, models


def pack_placements(placements):
    data = bytearray()
    for fields, name, bounds in placements.values():
        data.extend(struct.pack("<4IHI7f", *TILE, *fields))
        if bounds is not None:
            data.extend(struct.pack("<6f", *bounds))
        encoded = name.encode("ascii")
        data.extend(struct.pack("<I", len(encoded)))
        data.extend(encoded)
    return data


def merge(base, output_name):
    base = base.resolve(strict=True)
    require(output_name not in ("", ".", "..") and Path(output_name).name == output_name, "invalid output name")
    output = base / output_name
    require(not output.exists() and not output.is_symlink(), "output must not exist")
    placements, registry, models = prepare(base)
    # All sources validated before writing. Creation must be exclusive; never replace source assets.
    output.mkdir()
    for name, (_, path) in models.items():
        shutil.copyfile(path, output / name)
    (output / "dir_bin").write_bytes(pack_placements(placements))
    (output / "registry.json").write_text(json.dumps({"tile": TILE, "embedded": [
        {"parent": parent, "modd_index": index, "id": uid} for (parent, index), uid in registry.items()
    ]}, indent=2) + "\n", encoding="utf-8")
    tile, actual, kinds = read_raw(output)
    require(tile == TILE and actual == placements and kinds == {name: m[0] for name, m in models.items()},
            "merged raw readback differs")
    return {"tile": TILE, "instances": len(actual), "embedded": len(registry), "models": len(models),
            "wmo_models": sum(kind == 4 for kind in kinds.values()), "output": str(output)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_name", nargs="?", default="mixed-tile-0-32-48")
    args = parser.parse_args()
    try:
        print(json.dumps(merge(BASE, args.output_name), indent=2))
    except (ValueError, OSError, struct.error) as error:
        print(f"Complete tile merge failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
