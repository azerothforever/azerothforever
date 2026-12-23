#!/usr/bin/env python3
"""Validate a raw one-group VMAP048 M2 artifact against the existing assembler format."""

import argparse
import json
import math
from pathlib import Path
import struct
import sys


def inspect(path: Path) -> dict:
    data = path.read_bytes()
    if len(data) < 56 or data[:8] != b"VMAP048\0":
        raise ValueError("invalid raw VMAP header")
    vertices, groups, root, flags, group_id = struct.unpack_from("<5I", data, 8)
    if not vertices or groups != 1 or root or flags or group_id or any(data[28:56]):
        raise ValueError("unexpected one-group M2 header")
    position = 56

    def chunk(tag):
        nonlocal position
        if len(data) - position < 8:
            raise ValueError("truncated chunk")
        name, size = struct.unpack_from("<4sI", data, position)
        start = position + 8
        end = start + size
        if name != tag or end > len(data):
            raise ValueError("invalid raw model section")
        position = end
        return data[start:end]

    branches = chunk(b"GRP ")
    if len(branches) != 8:
        raise ValueError("invalid group branches")
    count, group_indices = struct.unpack("<2I", branches)
    if count != 1:
        raise ValueError("unexpected model group branches")
    indices = chunk(b"INDX")
    if len(indices) < 4:
        raise ValueError("missing triangle count")
    index_count = struct.unpack_from("<I", indices)[0]
    if not index_count or index_count != group_indices or index_count % 3 or len(indices) != 4 + 2 * index_count:
        raise ValueError("invalid triangle index block")
    triangle_indices = struct.unpack_from(f"<{index_count}H", indices, 4)
    if max(triangle_indices) >= vertices:
        raise ValueError("triangle index outside vertex buffer")

    vertex_data = chunk(b"VERT")
    if len(vertex_data) != 4 + 12 * vertices or struct.unpack_from("<I", vertex_data)[0] != vertices:
        raise ValueError("bad vertex block")
    coords = struct.unpack_from(f"<{3 * vertices}f", vertex_data, 4)
    if not all(math.isfinite(coord) for coord in coords) or position != len(data):
        raise ValueError("nonfinite vertex or trailing data")
    return {"format": "VMAP048", "bytes": len(data), "groups": 1, "vertices": vertices,
            "triangles": index_count // 3, "max_index": max(triangle_indices)}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(inspect(args.path), indent=2))
    except (OSError, ValueError, struct.error) as error:
        print(f"VMAP raw verification failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
