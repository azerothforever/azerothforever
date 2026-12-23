#!/usr/bin/env python3
"""Validate an isolated M2-only dir_bin and optional native VMAP tile outputs."""

import argparse
import json
import math
from pathlib import Path
import re
import struct
import sys

from verify_vmap_model import inspect


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def read_name(data, start, size):
    name = data[start:start + size].decode("ascii")
    require(size == 16 and re.fullmatch(r"FILE[0-9A-F]{8}\.xxx", name), "invalid model filename")
    return name, start + size


def verify(raw: Path, native: Path | None = None) -> dict:
    data = (raw / "dir_bin").read_bytes()
    position = 0
    instances = {}
    names = set()
    tile = None
    while position < len(data):
        fields = struct.unpack_from("<4IHI7fI", data, position)
        name, position = read_name(data, position + 54, fields[-1])
        require(fields[3:5] == (1, 0) and fields[5] and fields[5] not in instances, "invalid or duplicate placement")
        require(all(math.isfinite(v) for v in fields[6:13]) and fields[12] > 0, "invalid transform")
        if tile is None:
            tile = fields[:3]
        require(tile == fields[:3] and tile[1] < 64 and tile[2] < 64, "unexpected tile coordinates")
        instances[fields[5]] = (fields[4:13], name)
        names.add(name)
    require(bool(instances) and position == len(data), "empty or truncated placement file")
    require(names == {p.name for p in raw.glob("*.xxx")}, "raw model set differs from placement references")
    geometries = [inspect(raw / name) for name in names]
    result = {"map": tile[0], "tile_x": tile[1], "tile_y": tile[2], "instances": len(instances),
              "models": len(names), "triangles_in_unique_models": sum(g["triangles"] for g in geometries)}
    if native is None:
        return result

    map_id, x, y = tile
    tree = (native / f"{map_id:03}.vmtree").read_bytes()
    data = (native / f"{map_id:03}_{x:02}_{y:02}.vmtile").read_bytes()
    require(tree[:13] == b"VMAP_4.8\x01NODE" and data[:8] == b"VMAP_4.8", "invalid native headers")
    count = struct.unpack_from("<I", data, 8)[0]
    require(count == len(instances), "native count differs from raw")
    position = 12
    tree_refs = set()
    for _ in range(count):
        fields = struct.unpack_from("<IHI7f6fI", data, position)
        name, position = read_name(data, position + 66, fields[-1])
        require(fields[0] == 5 and instances.pop(fields[2], None) == (fields[1:10], name), "native transform differs")
        require(all(math.isfinite(v) for v in fields[10:16]) and
                all(fields[10+i] <= fields[13+i] for i in range(3)), "invalid native bounds")
        index = struct.unpack_from("<I", data, position)[0]
        require(index < count and index not in tree_refs, "invalid native tree reference")
        tree_refs.add(index)
        position += 4
    require(not instances and position == len(data), "native placements missing or trailing data")
    require({p.name for p in native.glob("*.vmo")} == {n + ".vmo" for n in names}, "native model set differs")
    for name in names:
        require((native / (name + ".vmo")).read_bytes()[:12] == b"VMAP_4.8WMOD", "invalid native model header")
    result["native_validated"] = True
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raw", type=Path)
    parser.add_argument("--native", type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.raw, args.native), indent=2))
    except (OSError, ValueError, struct.error) as error:
        print(f"M2 tile verification failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
