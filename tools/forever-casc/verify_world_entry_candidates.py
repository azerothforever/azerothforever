#!/usr/bin/env python3
"""Check candidate entry classifications against existing local ADT and native MAPS samples."""
import argparse
import collections
import json
import math
from pathlib import Path
import subprocess
import sys

from verify_start_candidates import float32

ROOT = Path(__file__).resolve().parents[2]
EXE = ROOT / "build-forever-protocol" / "Release" / "forever_world_entry_test.exe"
BATCHES = ("start-maps-0-31-43", "start-maps-1-30-12", "start-maps-1-32-37", "start-maps-1-39-33")


def expected(point):
    if point.get("native_status") != "native_point_verified":
        return "evidence_unavailable"
    source = float32(point["actual_height"])
    native = float32(point["native_runtime_height"])
    if (point["hole"] or point["native_runtime_hole"] or point["actual_area"] != point["native_runtime_area"]
            or native == -100000 or abs(source - native) >= .05):
        return "evidence_mismatch"
    if abs(float32(point["legacy_xyz"][2]) - source) > 1:
        return "height_mismatch"
    return "candidate_geometry_match"


def compare(exe, report):
    points = report["points"]
    if len(points) != report["unique_points"] or not 1 <= len(points) <= 32:
        raise ValueError("unexpected point count")
    counts = collections.Counter()
    source_only_height_mismatch = 0
    for point in points:
        if point.get("status") != "source_terrain_compared":
            raise ValueError("source point unavailable")
        native = point.get("native_status") == "native_point_verified"
        x, y, z = point["legacy_xyz"]
        tx, ty = math.floor(32 - float32(y) / 533.33333), math.floor(32 - float32(x) / 533.33333)
        if (tx, ty, point["legacy_map"]) != (point["tile_x"], point["tile_y"], point["map_id"]):
            raise ValueError("inventory identity mismatch")
        args = [str(exe), "--point", str(point["map_id"]), str(x), str(y), str(z), str(point["legacy_orientation"])]
        if native:
            args.extend(map(str, (tx, ty, point["wdt_id"], point["root_adt"], point["actual_height"],
                                  point["actual_area"], int(point["hole"]), point["native_runtime_height"],
                                  point["native_runtime_area"], int(point["native_runtime_hole"]))))
        elif not point["near_terrain_candidate"]:
            source_only_height_mismatch += 1
        result = subprocess.run(args, check=True, capture_output=True, text=True, timeout=20)
        actual = result.stdout.strip()
        if actual != expected(point):
            raise ValueError(f"candidate assessment mismatch: expected={expected(point)} actual={actual}")
        counts[actual] += 1
    return {"source_points": len(points), "native_points": report["native_verified_points"],
            "source_only_height_mismatch": source_only_height_mismatch, "classifications": dict(counts),
            "not_world_entry_authorization": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    cmd = [sys.executable, str(Path(__file__).with_name("verify_start_candidates.py")), "--client", str(args.client)]
    for name in BATCHES:
        cmd.extend(("--batch-name", name))
    process = subprocess.run(cmd, check=True, capture_output=True, text=True, encoding="utf-8",
                             errors="replace", timeout=240, cwd=ROOT)
    if len(process.stdout) > 1024 * 1024:
        raise ValueError("source report exceeds bound")
    report = json.loads(process.stdout)
    print(json.dumps(compare(EXE, report), sort_keys=True))


if __name__ == "__main__":
    main()
