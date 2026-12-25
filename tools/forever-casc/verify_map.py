#!/usr/bin/env python3
"""Independently inspect the deliberately uncompressed MAPS v9 verification artifact."""

import argparse
import json
import math
from pathlib import Path
import struct
import sys


def read_map(path: Path):
    data = path.read_bytes()
    if len(data) < 44:
        raise ValueError("truncated MAPS header")
    magic, version, build, *regions = struct.unpack_from("<4s10I", data)
    if (magic, version, build) != (b"MAPS", 9, 71619):
        raise ValueError("unexpected MAPS identity")
    position = 44
    blocks = []
    for offset, size in zip(regions[::2], regions[1::2]):
        if not size:
            if offset:
                raise ValueError("empty section has a nonzero offset")
            blocks.append(b"")
            continue
        if offset != position or offset + size > len(data):
            raise ValueError("MAPS section overlap, gap or truncation")
        blocks.append(data[offset:offset + size])
        position += size
    if position != len(data):
        raise ValueError("unexpected trailing MAPS bytes")

    area, height, liquid, holes = blocks
    if len(area) != 520 or struct.unpack_from("<4sHH", area)[:2] != (b"AREA", 0):
        raise ValueError("invalid area section")
    areas = struct.unpack_from("<256H", area, 8)
    if len(height) < 16:
        raise ValueError("missing height section")
    tag, flags, bottom, top = struct.unpack_from("<4sIff", height)
    samples = 129 * 129 + 128 * 128
    if tag != b"MHGT" or flags not in (0, 8) or len(height) != 16 + samples * 4 + (36 if flags else 0):
        raise ValueError("invalid float height section")
    values = struct.unpack_from(f"<{samples}f", height, 16)
    if not all(math.isfinite(value) for value in values) or min(values) != bottom or max(values) != top:
        raise ValueError("height samples disagree with header")
    v9 = values[:129 * 129]
    v8 = values[129 * 129:]
    if holes and len(holes) != 512:
        raise ValueError("invalid hole data")
    hole_words = struct.unpack("<256H", holes) if holes else (0,) * 256
    return data, build, samples, areas, v9, v8, liquid, hole_words


def inspect(path: Path, tile_x: int, tile_y: int, world_x: float, world_y: float) -> dict:
    data, build, samples, areas, v9, v8, liquid, hole_words = read_map(path)
    local_row = (32.0 - world_x / 533.33333 - tile_y) * 128
    local_col = (32.0 - world_y / 533.33333 - tile_x) * 128
    if not (0 <= local_row < 128 and 0 <= local_col < 128):
        raise ValueError("sample outside tile")
    row, col = int(local_row), int(local_col)
    x, y = local_row - row, local_col - col
    h00 = v9[row * 129 + col]
    h10 = v9[(row + 1) * 129 + col]
    h01 = v9[row * 129 + col + 1]
    h11 = v9[(row + 1) * 129 + col + 1]
    center = v8[row * 128 + col]
    if x + y < 1:
        if x > y:
            height_value = h00 * (1 - x - y) + h10 * (x - y) + center * 2 * y
        else:
            height_value = h00 * (1 - x - y) + h01 * (y - x) + center * 2 * x
    elif x > y:
        height_value = h11 * (x + y - 1) + h10 * (x - y) + center * 2 * (1 - x)
    else:
        height_value = h11 * (x + y - 1) + h01 * (y - x) + center * 2 * (1 - y)

    cell = (row // 8) * 16 + col // 8
    hole_bit = ((row % 8) // 2) * 4 + (col % 8) // 2
    result = {
        "format": "MAPS v9",
        "build": build,
        "bytes": len(data),
        "height_samples": samples,
        "sample_height": round(height_value, 4),
        "sample_area": areas[cell],
        "sample_hole": bool(hole_words[cell] & (1 << hole_bit)),
        "cells_with_holes": sum(bool(word) for word in hole_words),
        "wet_squares": 0,
    }
    if liquid:
        if len(liquid) != 16 + 512 + 256 + 129 * 129 * 4:
            raise ValueError("unexpected full liquid map size")
        tag, flags, global_flag, global_type, off_x, off_y, w, h, _ = struct.unpack_from("<4sBBHBBBBf", liquid)
        if (tag, flags, off_x, off_y, w, h) != (b"MLIQ", 0, 0, 0, 129, 129):
            raise ValueError("unexpected liquid section layout")
        entries = struct.unpack_from("<256H", liquid, 16)
        liquid_flags = liquid[528:784]
        levels = struct.unpack_from("<16641f", liquid, 784)
        if not all(math.isfinite(level) for level in levels):
            raise ValueError("nonfinite liquid height")
        wet = [levels[y * 129 + x] for y in range(128) for x in range(128)
               if levels[y * 129 + x] != -500.0]
        result["wet_squares"] = len(wet)
        result["liquid_types"] = sorted({entry for entry, flag in zip(entries, liquid_flags) if flag})
        result["wet_height_range"] = [min(wet), max(wet)] if wet else []
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    parser.add_argument("tile_x", type=int)
    parser.add_argument("tile_y", type=int)
    parser.add_argument("world_x", type=float)
    parser.add_argument("world_y", type=float)
    args = parser.parse_args()
    try:
        print(json.dumps(inspect(args.path, args.tile_x, args.tile_y, args.world_x, args.world_y), indent=2))
    except (OSError, ValueError, struct.error) as exc:
        print(f"Map verification failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
