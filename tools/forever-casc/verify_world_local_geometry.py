#!/usr/bin/env python3
"""Classify all eight local birth location records using independent verified geometry."""
import argparse
import collections
import json
import math
from pathlib import Path
import subprocess
import sys

from verify_start_candidates import float32
from verify_world_entry_candidates import BATCHES, EXE, ROOT

HERE = Path(__file__).resolve().parent
OLD = {(0, 32, 48): "pilot_points", (1, 32, 37): "second_points", (0, 31, 43): "third_points"}


def run(client, script, *args):
    result = subprocess.run([sys.executable, str(HERE / script), "--client", str(client), *args],
                            cwd=ROOT, check=True, capture_output=True, text=True, encoding="utf-8", timeout=600)
    if len(result.stdout) > 1024 * 1024:
        raise ValueError("oversized verification output")
    return json.loads(result.stdout)


def key(point):
    return point["map_id"], point["tile_x"], point["tile_y"]


def xyz(point):
    return tuple(map(float32, point["legacy_xyz"]))


def compare_point(point, native, underground=False, fixture=False):
    tile = key(point)
    pos = xyz(point)
    if tuple(map(float32, native["xyz"])) != pos:
        raise ValueError("native candidate coordinates differ")
    if "tile" in native and tuple(native["tile"]) != tile:
        raise ValueError("native tile differs")
    if underground:
        src = native["source"]
        terrain = native["native_surface"], src["area"], src["hole"]
        raw = native["raw_projection"]
        heights = [h for _, h in raw["heights"]]
        wmo = (raw["parent"], raw["root_id"], raw["logical_group"], min(heights), max(heights),
               native["parent"], native["root_id"], native["group_id"], native["floor"], native["ceiling"])
        nav = native["start_world"]
        distance = native["start_distance"]
        grounded = native["nav_status"] == "verified_local" and native["ground"] > 0
        hit = True
    else:
        terrain = native["terrain_height"], native["area"], native.get("hole", point.get("native_runtime_hole"))
        nav = native["nearest_world"]
        distance = native["nav_distance"]
        grounded = native.get("nav_found", native.get("nav_status") == "verified_local")
        hit = native["static_hit"]
        wmo = ()
    if terrain[2] is None or not grounded or not native["vertical_los"] or not math.isfinite(distance):
        raise ValueError("local source/native support unavailable")
    if "source" in native:
        source = native["source"] if underground else native["source"][0]
        if (abs(source["height"] - point["actual_height"]) >= .05 or source["area"] != point["actual_area"]
                or source["hole"] != point["hole"]):
            raise ValueError("independent source sample differs")
    args = ("--local", tile[0], *pos, point["legacy_orientation"], *tile[1:],
            point["wdt_id"], point["root_adt"], point["actual_height"], point["actual_area"], int(point["hole"]),
            terrain[0], terrain[1], int(terrain[2]), int(hit), int(native["vertical_los"]),
            *nav, distance, int(grounded), *wmo)
    result = subprocess.run([str(EXE), *map(str, args)], check=True, capture_output=True, text=True, timeout=20)
    if result.stdout.strip() != "candidate_local_geometry_match":
        raise ValueError(f"local candidate rejected: {tile} {pos} {result.stdout.strip()}")
    report = dict(tile=tile, xyz=pos, orientation=point["legacy_orientation"],
                support="underground_wmo" if underground else "terrain", distance=distance,
                  local_path_verified="path_polygons" in native, classification=result.stdout.strip())
    if fixture:
        report["fixture"] = args[1:]
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--fixture", action="store_true", help="include offline test geometry arguments")
    args = parser.parse_args()
    points = run(args.client, "verify_start_candidates.py",
                 *(v for batch in BATCHES for v in ("--batch-name", batch)))["points"]
    if len(points) != 8 or any(p["status"] != "source_terrain_compared" for p in points):
        raise ValueError("expected eight verified source points")
    old = run(args.client, "verify_entry_collision.py", "--second-tile", "--third-tile")
    reports = {tile: old[label] for tile, label in OLD.items()}
    for flag in ((), ("--fifth-tile",)):
        modern = run(args.client, "verify_modern_navigation.py", *flag)
        reports[tuple(modern["tile"])] = [modern]
    underground = run(args.client, "verify_underground_navigation.py")
    reports[tuple(underground["tile"])] = [underground]
    rows = []
    for tile, candidates in reports.items():
        matches = [p for p in points if key(p) == tile]
        if not matches:
            raise ValueError("unexpected native tile")
        if tile in OLD:
            if len(matches) != len(candidates):
                raise ValueError("native point count differs")
            native_by_point = {(tuple(map(float32, n["xyz"])), n["orientation"]): n for n in candidates}
            for p in matches:
                rows.append(compare_point(p, native_by_point[(xyz(p), p["legacy_orientation"])], fixture=args.fixture))
        else:
            if len(candidates) != 1:
                raise ValueError("unexpected modern geometry count")
            for p in matches:
                rows.append(compare_point(p, candidates[0], candidates[0] is underground, fixture=args.fixture))
    if len(rows) != len(points) or len(reports) != 6:
        raise ValueError("incomplete local geometry coverage")
    print(json.dumps(dict(points=rows, counts=dict(collections.Counter(r["support"] for r in rows)),
                          local_path_records=sum(r["local_path_verified"] for r in rows),
                          not_entry_authorization=True), sort_keys=True))


if __name__ == "__main__":
    main()
