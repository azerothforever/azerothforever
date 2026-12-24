#!/usr/bin/env python3
"""Compare real start candidates against preserved MLQ2 source layers, not entry authorization."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys

from run_map_batch import BASE, ROOT
from verify_liquid_query import compare_point, squares
from verify_start_candidates import float32, root_index
from verify_world_entry_candidates import BATCHES

EXE = ROOT / "build-forever-casc" / "Release" / "forever_liquid_query.exe"
SIDECARS = {
    (0, 32, 48): (20027, "d8bf923975ce1fef0beffcf27cfdfafd44e961ecf61b0e3735ed93af10cf7f73"),
    (1, 30, 12): (7007, "f3373f8702de90f40da471818439dbf8a635c122747542d0dd19fd8405718023"),
    (1, 39, 33): (53042, "a8e3c16fbbb01150d2459aee903e8e4c6d54787aebbe591a4e4387f3eabe1667"),
}
MULTILAYER = {(1, 30, 12), (1, 39, 33)}


def world_to_cell(x, y, tx, ty):
    x, y = float32(x), float32(y)
    if (type(tx) is not int or type(ty) is not int or not 0 <= tx < 64 or not 0 <= ty < 64
            or math.floor(32 - y / 533.33333) != tx or math.floor(32 - x / 533.33333) != ty):
        raise ValueError("coordinate outside verified tile")
    row = float32((32 - x / 533.33333 - ty) * 128)
    column = float32((32 - y / 533.33333 - tx) * 128)
    if not 0 <= row < 128 or not 0 <= column < 128:
        raise ValueError("coordinate outside local grid")
    r, c = math.floor(row / 8), math.floor(column / 8)
    return r * 16 + c, column - c * 8, row - r * 8


def read_sidecar(path, tile):
    size, digest = SIDECARS[tile]
    if path.resolve() != path or path.parent != BASE.resolve() or not path.is_file() or path.stat().st_size != size:
        raise ValueError("unexpected sidecar path or size")
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError("sidecar hash mismatch")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve() != manifest or manifest.stat().st_size > 2 * 1024**2:
        raise ValueError("unsafe manifest")
    roots = root_index(manifest.read_bytes())
    cmd = [sys.executable, str(Path(__file__).with_name("verify_start_candidates.py")), "--client", str(args.client)]
    for name in BATCHES:
        cmd.extend(("--batch-name", name))
    proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, check=True, text=True,
                          encoding="utf-8", errors="replace", timeout=240)
    if len(proc.stdout) > 1024 * 1024:
        raise ValueError("source report exceeds bound")
    report = json.loads(proc.stdout)
    points = report["points"]
    if len(points) != 8 or report["native_verified_points"] != 5:
        raise ValueError("unexpected candidate evidence count")
    results = []
    for tile in SIDECARS:
        path = BASE / ("layered-%d-%d-%d.mliq2" % tile)
        data = read_sidecar(path, tile)
        root = roots[tile]
        identity = (*tile, root["wdt_id"], root["root_adt"])
        covered = squares(data, identity)
        selected = [p for p in points if (p.get("map_id"), p.get("tile_x"), p.get("tile_y")) == tile]
        if not selected:
            raise ValueError("source candidate unavailable")
        for point in selected:
            if (point["status"] != "source_terrain_compared"
                    or point["wdt_id"] != root["wdt_id"] or point["root_adt"] != root["root_adt"]
                    or point["legacy_map"] != tile[0]):
                raise ValueError("source candidate identity differs")
            if tile in MULTILAYER and point["native_status"] != "no_verified_batch_artifact":
                raise ValueError("unexpected legacy MAPS evidence")
            x, y, z = map(float32, point["legacy_xyz"])
            cell, column, row = world_to_cell(x, y, *tile[1:])
            layers = compare_point(EXE, path, identity, covered, cell, column, row)
            results.append(dict(tile=tile, pairs=point["candidate_pairs"], xyz=(x, y, z),
                                terrain=point["actual_height"], area=point["actual_area"], hole=point["hole"],
                                delta=point["absolute_delta"], near_terrain=point["near_terrain_candidate"],
                                native_status=point["native_status"], cell=cell, column=column, row=row,
                                layers=layers))
        for invalid in ((cell, "nan", row), (cell, "8", row), (256, column, row)):
            negative = subprocess.run([str(EXE), str(path), "71619", *map(str, identity), *map(str, invalid)],
                                      capture_output=True, timeout=10)
            if negative.returncode == 0:
                raise ValueError("invalid native local query accepted")
        wrong = (*identity[:4], identity[4]+1)
        negative = subprocess.run([str(EXE), str(path), "71619", *map(str, wrong), "0", "0", "0"],
                                  capture_output=True, timeout=10)
        if negative.returncode == 0 or read_sidecar(path, tile) != data:
            raise ValueError("wrong source identity accepted or sidecar changed")
    if sum(tuple(p["tile"]) in MULTILAYER for p in results) != 2 or len(results) != 3:
        raise ValueError("incomplete precise multilayer and pilot checks")
    source_only = [p for p in points if p["native_status"] != "native_point_verified"
                   and (p["map_id"], p["tile_x"], p["tile_y"]) not in MULTILAYER]
    if len(source_only) != 1:
        raise ValueError("unexpected remaining source-only candidate")
    point = source_only[0]
    tile = (point["map_id"], point["tile_x"], point["tile_y"])
    if (tile != (0, 28, 28) or point["status"] != "source_terrain_compared"
            or point["native_status"] != "no_verified_batch_artifact"
            or point["wdt_id"] != roots[tile]["wdt_id"] or point["root_adt"] != roots[tile]["root_adt"]
            or point["near_terrain_candidate"] or point["absolute_delta"] <= 1):
        raise ValueError("source-only candidate evidence differs")
    unresolved = dict(tile=tile, xyz=point["legacy_xyz"], pairs=point["candidate_pairs"],
                      terrain=point["actual_height"], area=point["actual_area"], hole=point["hole"],
                      delta=point["absolute_delta"], native_status=point["native_status"],
                      liquid_evidence="no_verified_sidecar")
    print(json.dumps(dict(source_points=8, geometry_evidence_unavailable=3, candidates=results,
                          source_only=unresolved, not_entry_authorization=True), sort_keys=True))


if __name__ == "__main__":
    main()
