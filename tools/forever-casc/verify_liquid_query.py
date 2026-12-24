#!/usr/bin/env python3
"""Compare the native local MLQ2 query against independent Python geometry."""
import argparse
import collections
import json
import math
import pathlib
import struct
import subprocess

from verify_liquid_layers import HEADER, LAYER, verify


def squares(data, identity):
    verify(data, identity)
    pos = HEADER.size
    covered = collections.defaultdict(list)
    while pos < len(data):
        (cell, index, liquid_type, raw, _, sound, x, y, width, height,
         _, _, coverage, present, fish, deep, n) = LAYER.unpack_from(data, pos)
        pos += LAYER.size
        heights = struct.unpack_from(f"<{n}f", data, pos)
        depths = data[pos + n * 4:pos + n * 5]
        pos += n * 5
        for row in range(y, y + height):
            for column in range(x, x + width):
                bit = 1 << (row * 8 + column)
                if not coverage & bit:
                    continue
                stride = width + 1
                i = (row - y) * stride + column - x
                corners = (i, i + 1, i + stride, i + stride + 1)
                hs = [heights[j] for j in corners]
                # Use four explicit weights instead of nested native lerps.
                candidate = (hs[0] * 3 + hs[1] + hs[2] * 9 + hs[3] * 3) / 16
                covered[cell, column, row].append(dict(index=index, type=liquid_type,
                    raw=raw, sound=sound, attributes=present, fishable=int(bool(fish & bit)),
                    deep=int(bool(deep & bit)), heights=hs, depth=[depths[j] for j in corners],
                    candidate_height=candidate))
    return covered


def expected_layers(covered, cell, column, row):
    if (type(cell) is not int or not 0 <= cell < 256
            or not math.isfinite(column) or not math.isfinite(row)
            or not 0 <= column < 8 or not 0 <= row < 8):
        raise ValueError("invalid liquid query coordinate")
    x, y = math.floor(column), math.floor(row)
    u, v = column - x, row - y
    weights = ((1-u)*(1-v), u*(1-v), (1-u)*v, u*v)
    return [dict(layer, candidate_height=math.fsum(h*w for h, w in zip(layer["heights"], weights)))
            for layer in covered.get((cell, x, y), [])]


def compare_point(exe, path, identity, covered, cell, column, row):
    expected = expected_layers(covered, cell, column, row)
    args = [str(exe), str(path), "71619", *map(str, identity), str(cell), str(column), str(row)]
    output = subprocess.check_output(args, text=True, timeout=30)
    if len(output) > 128 * 1024:
        raise ValueError("liquid query output exceeds bound")
    actual = json.loads(output)
    if not isinstance(actual, list) or len(actual) != len(expected):
        raise ValueError("query layer count mismatch")
    for got, want in zip(actual, expected):
        if not math.isclose(got["candidate_height"], want["candidate_height"], rel_tol=1e-12, abs_tol=1e-9):
            raise ValueError("candidate geometry mismatch")
        if {k: v for k, v in got.items() if k != "candidate_height"} != {
                k: v for k, v in want.items() if k != "candidate_height"}:
            raise ValueError("layer attributes/corners mismatch")
    return actual


def compare(exe, path, identity):
    if path.stat().st_size > 8 * 1024 * 1024:
        raise ValueError("file exceeds size bound")
    covered = squares(path.read_bytes(), identity)
    choices = []
    if covered:
        choices.append(max(covered, key=lambda p: len(covered[p])))
    for group in (lambda p: len(covered[p]) > 1, lambda p: len(covered[p]) == 1):
        candidate = next((p for p in covered if group(p)), None)
        if candidate is not None:
            choices.append(candidate)
    by_cell = collections.defaultdict(dict)
    for point, rows in covered.items():
        for layer in rows:
            by_cell[point[0]].setdefault(layer["type"], point)
    mixed = next((row for row in by_cell.values() if len(row) > 1), None)
    if mixed:
        choices.extend(mixed.values())
    dry = next((p for p in ((cell, x, y) for cell in range(256)
                           for y in range(8) for x in range(8)) if p not in covered), None)
    if dry:
        choices.append(dry)
    count = 0
    for cell, col, row in dict.fromkeys(choices):
        actual = compare_point(exe, path, identity, covered, cell, col + .25, row + .75)
        print(f"cell={cell} column={col} row={row} layers={len(actual)} "
              f"types={[item['type'] for item in actual]}")
        count += 1
    return count


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("exe", type=pathlib.Path)
    parser.add_argument("path", type=pathlib.Path)
    parser.add_argument("identity", nargs=5, type=int)
    args = parser.parse_args()
    print(f"validated_points={compare(args.exe.resolve(), args.path, tuple(args.identity))}")
