#!/usr/bin/env python3
"""Verify mixed M2/WMO raw placements and native model meshes."""

import argparse
import json
import math
from pathlib import Path
import struct
import sys

from verify_vmap_tile import read_name, require
from verify_vmap_wmo import raw_model, verify_native_model


def read_raw(raw):
    data = (raw / "dir_bin").read_bytes()
    pos, tile = 0, None
    instances, model_types = {}, {}
    while pos < len(data):
        fields = struct.unpack_from("<4IHI7f", data, pos)
        if tile is None:
            tile = fields[:3]
        require(tile == fields[:3] and tile[1] < 64 and tile[2] < 64, "unexpected tile")
        flags, unique_id = fields[3], fields[5]
        require(flags in (1, 4) and unique_id and unique_id not in instances, "bad mixed placement")
        require(all(math.isfinite(v) for v in fields[6:13]) and fields[12] > 0, "bad transform")
        pos += 50
        bounds = None
        if flags == 4:
            bounds = struct.unpack_from("<6f", data, pos)
            require(all(math.isfinite(v) for v in bounds) and all(bounds[i] <= bounds[i+3] for i in range(3)),
                    "bad raw WMO bounds")
            pos += 24
        name_length = struct.unpack_from("<I", data, pos)[0]
        name, pos = read_name(data, pos + 4, name_length)
        require(model_types.setdefault(name, flags) == flags, "conflicting model types")
        instances[unique_id] = (fields[3:], name, bounds)
    require(instances and set(model_types) == {p.name for p in raw.glob("*.xxx")}, "raw model set mismatch")
    return tile, instances, model_types


def verify(raw, native):
    tile, instances, model_types = read_raw(raw)
    models = {name: raw_model(raw / name, m2=flags == 1) for name, flags in model_types.items()}
    map_id, x, y = tile
    tree = (native / f"{map_id:03}.vmtree").read_bytes()
    data = (native / f"{map_id:03}_{x:02}_{y:02}.vmtile").read_bytes()
    require(tree[:13] == b"VMAP_4.8\x01NODE" and data[:8] == b"VMAP_4.8", "invalid native headers")
    count = struct.unpack_from("<I", data, 8)[0]
    require(count == len(instances), "native count differs")
    pos, references = 12, set()
    for _ in range(count):
        fields = struct.unpack_from("<IHI7f6fI", data, pos)
        name, pos = read_name(data, pos + 66, fields[-1])
        source = instances.pop(fields[2], None)
        require(source is not None and (fields[0] == 5 if source[0][0] == 1 else fields[0] == 4) and
                fields[1:10] == source[0][1:] and name == source[1], "native instance differs")
        bounds = fields[10:16]
        require(all(math.isfinite(v) for v in bounds) and all(bounds[i] <= bounds[3+i] for i in range(3)),
                "bad native bounds")
        if source[2] is not None:
            require(source[2] == bounds, "WMO bounds differ")
        reference = struct.unpack_from("<I", data, pos)[0]
        require(reference < count and reference not in references, "bad tree reference")
        references.add(reference)
        pos += 4
    require(not instances and pos == len(data), "native placement mismatch")
    require({p.name for p in native.glob("*.vmo")} == {name + ".vmo" for name in models}, "native model set differs")
    for name, model in models.items():
        verify_native_model(native / (name + ".vmo"), model)
    return {"tile": tile, "instances": count, "models": {
            name: {"type": "M2" if model_types[name] == 1 else "WMO",
            "groups": len(model[1]), "vertices": sum((len(g[3])-4)//12 for g in model[1]),
            "triangles": sum(len(g[4])//3 for g in model[1])} for name, model in models.items()},
            "native_validated": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raw", type=Path)
    parser.add_argument("native", type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.raw, args.native), indent=2))
    except (ValueError, OSError, struct.error) as error:
        print(f"Mixed VMAP verification failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
