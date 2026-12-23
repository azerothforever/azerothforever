#!/usr/bin/env python3
"""Verify one-group WMO samples against raw and native VMAP files."""

import argparse
import json
import math
from pathlib import Path
import struct
import sys

from verify_vmap_tile import read_name, require


def chunk(data, offset, tag):
    name, size = struct.unpack_from("<4sI", data, offset)
    end = offset + 8 + size
    require(name == tag and end <= len(data), "invalid model chunk")
    return data[offset + 8:end], end


def raw_model(path, m2=False):
    data = path.read_bytes()
    require(data[:8] == b"VMAP048\0", "invalid raw magic")
    vertices, groups, root, flags, group = struct.unpack_from("<5I", data, 8)
    bound = struct.unpack_from("<6f", data, 28)
    liquid_flags = struct.unpack_from("<I", data, 52)[0]
    require(groups == 1 and vertices and liquid_flags in (0, 3), "unsupported raw model")
    require((root != 0 and not m2) or (m2 and not root and not flags and not group and not liquid_flags),
            "unexpected raw model type")
    require(all(math.isfinite(v) for v in bound) and all(bound[i] <= bound[i+3] for i in range(3)), "bad group bounds")
    branches, pos = chunk(data, 56, b"GRP ")
    indices, pos = chunk(data, pos, b"INDX")
    verts, pos = chunk(data, pos, b"VERT")
    index_count = struct.unpack_from("<I", indices)[0]
    require(struct.unpack("<2I", branches) == (1, index_count), "incorrect group branch")
    require(index_count and index_count % 3 == 0 and len(indices) == 4 + 2*index_count, "bad index block")
    require(len(verts) == 4 + 12*vertices and struct.unpack_from("<I", verts)[0] == vertices, "bad vertex block")
    mesh = struct.unpack_from(f"<{index_count}H", indices, 4)
    require(max(mesh) < vertices and all(math.isfinite(v) for v in struct.unpack_from(f"<{3*vertices}f", verts, 4)),
            "invalid mesh geometry")
    native_liquid = b""
    liquid_info = None
    if liquid_flags:
        liquid, pos = chunk(data, pos, b"LIQU")
        liquid_type, xv, yv, xt, yt, cx, cy, cz, material = struct.unpack_from("<5I3fH", liquid)
        require(liquid_type and xt and yt and xv == xt+1 and yv == yt+1, "invalid raw liquid dimensions")
        heights = xv * yv
        tiles = xt * yt
        require(len(liquid) == 34 + heights*4 + tiles and all(math.isfinite(v) for v in (cx, cy, cz)),
                "invalid raw liquid payload")
        values = struct.unpack_from(f"<{heights}f", liquid, 34)
        require(all(math.isfinite(v) for v in values), "nonfinite raw liquid height")
        tile_flags = liquid[34 + 4*heights:]
        native_liquid = struct.pack("<2I3fI", xt, yt, cx, cy, cz, liquid_type) + liquid[34:]
        liquid_info = {"type": liquid_type, "material": material, "dimensions": (xt, yt), "heights": heights,
                       "wet_tiles": sum(flag & 15 != 15 for flag in tile_flags), "min_height": min(values),
                       "max_height": max(values)}
    require(pos == len(data), "trailing model data")
    return root, flags, group, bound, verts, mesh, native_liquid, liquid_info


def read_placements(data, native=False):
    count = struct.unpack_from("<I", data, 8)[0] if native else None
    pos = 12 if native else 0
    placements = {}
    tile = None
    tree_refs = set()
    while pos < len(data):
        if not native:
            candidate = struct.unpack_from("<3I", data, pos)
            if tile is None:
                tile = candidate
            require(tile == candidate and tile[1] < 64 and tile[2] < 64, "unexpected raw tile")
            pos += 12
        fields = struct.unpack_from("<IHI7f6fI", data, pos)
        name, pos = read_name(data, pos + 66, fields[-1])
        require(fields[0] == 4 and fields[2] and fields[2] not in placements, "invalid WMO placement")
        require(all(math.isfinite(v) for v in fields[3:16]) and fields[9] > 0 and
                all(fields[10+i] <= fields[13+i] for i in range(3)), "invalid WMO placement transform")
        placements[fields[2]] = (fields[:-1], name)
        if native:
            index = struct.unpack_from("<I", data, pos)[0]
            require(index < count and index not in tree_refs, "invalid native tree reference")
            tree_refs.add(index)
            pos += 4
    require(bool(placements) and pos == len(data) and (count is None or count == len(placements)),
            "bad placement count")
    return tile, placements


def verify_native_model(path, model):
    root, flags, group, bound, verts, mesh, native_liquid, _ = model
    data = path.read_bytes()
    require(data[:12] == b"VMAP_4.8WMOD" and data[20:24] == b"GMOD", "invalid native WMO header")
    require(struct.unpack_from("<I", data, 16)[0] == root and struct.unpack_from("<I", data, 24)[0] == 1,
            "native root or group count differs")
    require(struct.unpack_from("<6f2I", data, 28) == (*bound, flags, group), "native group header differs")
    native_verts, pos = chunk(data, 60, b"VERT")
    native_mesh, pos = chunk(data, pos, b"TRIM")
    require(native_verts == verts and len(native_mesh) == 4 + 4*len(mesh), "native mesh dimensions differ")
    require(struct.unpack_from("<I", native_mesh)[0] == len(mesh)//3 and
            struct.unpack_from(f"<{len(mesh)}I", native_mesh, 4) == mesh, "native triangle indices differ")
    require(data[pos:pos+4] == b"MBIH", "missing native mesh BIH")
    size = struct.unpack_from("<I", data, pos + 28)[0]
    pos += 32 + size * 4
    count = struct.unpack_from("<I", data, pos)[0]
    pos += 4 + count * 4
    actual_liquid, pos = chunk(data, pos, b"LIQU")
    require(actual_liquid == native_liquid and data[pos:pos+4] == b"GBIH", "native WMO liquid differs")


def verify(raw, native=None):
    tile, placements = read_placements((raw / "dir_bin").read_bytes())
    names = {name for _, name in placements.values()}
    require(names == {p.name for p in raw.glob("*.xxx")}, "raw model references differ")
    models = {name: raw_model(raw / name) for name in names}
    result = {"tile": tile, "instances": len(placements), "models": {}}
    for name, (root, flags, group, bound, verts, mesh, native_liquid, info) in models.items():
        result["models"][name] = {"root": root, "group": group, "flags": flags,
                                  "vertices": (len(verts)-4)//12, "triangles": len(mesh)//3}
        if info is not None:
            result["models"][name]["liquid"] = info
    if native is None:
        return result
    map_id, x, y = tile
    tree = (native / f"{map_id:03}.vmtree").read_bytes()
    data = (native / f"{map_id:03}_{x:02}_{y:02}.vmtile").read_bytes()
    require(tree[:13] == b"VMAP_4.8\x01NODE" and data[:8] == b"VMAP_4.8", "invalid native header")
    require(read_placements(data, native=True)[1] == placements, "native WMO placement differs from raw")
    require({p.name for p in native.glob("*.vmo")} == {n + ".vmo" for n in names}, "native model set differs")
    for name, model in models.items():
        verify_native_model(native / (name + ".vmo"), model)
    result["native_validated"] = True
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raw", type=Path)
    parser.add_argument("--native", type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.raw, args.native), indent=2))
    except (ValueError, OSError, struct.error) as error:
        print(f"WMO verification failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
