#!/usr/bin/env python3
"""Independently validate the experimental local MLQ2 v1 sidecar."""
import argparse
import collections
import json
import math
import pathlib
import struct

HEADER = struct.Struct("<4sIIIHHIII")
LAYER = struct.Struct("<HHHHIIBBBBffQB3xQQI")


def verify(data, identity):
    if not HEADER.size <= len(data) <= 8 * 1024 * 1024:
        raise ValueError("invalid file size")
    magic, version, build, map_id, tx, ty, wdt, root, count = HEADER.unpack_from(data)
    if (magic, version, build) != (b"MLQ2", 1, 71619) or (
        map_id, tx, ty, wdt, root
    ) != identity or not (tx < 64 and ty < 64 and wdt and root and 0 < count <= 16384):
        raise ValueError("invalid identity or layer count")
    pos = HEADER.size
    groups = collections.defaultdict(list)
    heights = wet = attrs = 0
    last_cell = -1
    cell_attributes = None
    for _ in range(count):
        if pos + LAYER.size > len(data):
            raise ValueError("truncated layer")
        (cell, index, liquid_type, raw, effective, sound, x, y, width, height,
         lo, hi, coverage, present, fish, deep, n) = LAYER.unpack_from(data, pos)
        if not (0 <= cell < 256 and cell >= last_cell and index == len(groups[cell]) < 64
                and effective == 0 and 0 < width <= 8 - x and 0 < height <= 8 - y
                and math.isfinite(lo) and math.isfinite(hi) and lo <= hi
                and present in (0, 1) and (present or not (fish or deep))
                and data[pos + 37:pos + 40] == b"\0" * 3 and n == (width + 1) * (height + 1)):
            raise ValueError("invalid layer header")
        if cell == last_cell and cell_attributes != (present, fish, deep):
            raise ValueError("inconsistent cell attributes")
        cell_attributes = (present, fish, deep)
        allowed = sum(1 << (row * 8 + col) for row in range(y, y + height)
                      for col in range(x, x + width))
        if coverage & ~allowed:
            raise ValueError("coverage outside rectangle")
        pos += LAYER.size
        if pos + n * 5 > len(data):
            raise ValueError("truncated vertices")
        if not all(map(math.isfinite, struct.unpack_from(f"<{n}f", data, pos))):
            raise ValueError("invalid height")
        pos += n * 5
        last_cell = cell
        groups[cell].append((liquid_type, coverage))
        heights += n
        wet += coverage.bit_count()
        attrs += present
    if pos != len(data):
        raise ValueError("trailing bytes")
    overlaps = mixed = multi_wet = 0
    for rows in groups.values():
        occupied = overlap = 0
        types = set()
        wet_layers = 0
        for liquid_type, coverage in rows:
            if coverage:
                wet_layers += 1
                types.add(liquid_type)
                overlap |= occupied & coverage
                occupied |= coverage
        overlaps += overlap.bit_count()
        mixed += len(types) > 1
        multi_wet += wet_layers > 1
    return dict(layers=count, cells=len(groups), max_layers=max(map(len, groups.values())),
                multi_wet_cells=multi_wet, overlap_squares=overlaps, mixed_cells=mixed,
                heights=heights, depth_bytes=heights, wet_squares=wet, attributes=attrs)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("path", type=pathlib.Path)
    parser.add_argument("identity", nargs=5, type=int, metavar="ID")
    args = parser.parse_args()
    if args.path.stat().st_size > 8 * 1024 * 1024:
        parser.error("file exceeds size bound")
    print(json.dumps(verify(args.path.read_bytes(), tuple(args.identity)), sort_keys=True))
