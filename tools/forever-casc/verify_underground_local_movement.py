"""Join the verified underground WMO, terrain and ground path to the offline candidate state."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from run_map_batch import ROOT
from verify_entity_static_evidence import query_static
from verify_entity_surface_evidence import classify, samples
from verify_entity_terrain_evidence import ground, load_grid, local, verify_samples, world_ray
from verify_entry_collision import files
from verify_local_movement_fixture import EXE, EXPECTED
from verify_local_navigation_path import query_path
from verify_start_candidates import float32
from verify_underground_navigation import NAV, HASHES, MODERN, TARGET, XYZ
from verify_world_local_geometry import run

IDENTITY = (0, 28, 28, 775971, 777127)


def payload(fixture, origin, end, source, native, path, report):
    if (len(fixture) != 32 or tuple(fixture[i] for i in (0, 5, 6, 7, 8)) != IDENTITY
            or tuple(map(float32, fixture[1:4])) != origin):
        raise ValueError("underground origin fixture differs")
    values = [*end, float32(fixture[4])]
    for point in (origin, end):
        for s in (source[point[:2]], native[point[:2]]):
            values.extend((s["height"], s["area"], int(s["hole"])))
    for label in ("start", "end"):
        values.extend((*path[label + "_projection"], path[label + "_distance"], 1))
    values.extend((1, 2, 1, path["path_polygons"], path["path_points"], path["length"]))
    raw = report["raw_projection"]
    heights = [h for _, h in raw["heights"]]
    ident = (raw["parent"], raw["root_id"], raw["logical_group"])
    native_ident = (report["parent"], report["root_id"], report["group_id"])
    support = (*ident, min(heights), max(heights), *native_ident, report["floor"], report["ceiling"],
               *ident, report["target_raw_floor"], report["target_raw_ceiling"],
               *native_ident, report["target_floor"], report["target_ceiling"],
               int(report["vertical_los"]), int(report["target_vertical_los"]))
    if len(values) != 32 or len(support) != 22:
        raise ValueError("underground fixture field count differs")
    rows = [" ".join(map(str, row)) + "\n" for row in (values, support)]
    if any(not row.isascii() or len(row) > 511 for row in rows):
        raise ValueError("underground movement fixture length exceeds bound")
    return "".join(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    points = run(args.client, "verify_world_local_geometry.py", "--fixture")["points"]
    choices = [p for p in points if tuple(p["tile"]) == IDENTITY[:3]]
    if len(points) != 8 or len(choices) != 1 or choices[0]["support"] != "underground_wmo":
        raise ValueError("unexpected underground entry records")
    point = choices[0]
    origin = tuple(map(float32, point["xyz"]))
    if origin != XYZ or point["classification"] != "candidate_local_geometry_match":
        raise ValueError("unexpected underground start location")
    report = run(args.client, "verify_underground_navigation.py")
    end = (*TARGET, float32(report["target_raw_floor"]))
    if tuple(map(float32, report["target_xy"])) != TARGET:
        raise ValueError("underground target differs")
    vmaps = files(NAV / "vmaps", 66)
    if files(NAV / "mmaps", 2) != HASHES:
        raise ValueError("underground path MMAP differs")
    square, grid_path, digest = load_grid(IDENTITY, {})
    source, native = samples(args.client, IDENTITY, {origin[:2], end[:2]})
    for p in (origin, end):
        independent = ground(square, *local(*p[:2], *IDENTITY[1:3]))
        if classify(p[2], source[p[:2]], native[p[:2]], independent, True) != "below_surface":
            raise ValueError("underground terrain support mismatch")
    sample_count = verify_samples(args.client, IDENTITY, square, {(origin, end)})
    ray = world_ray(square, IDENTITY, origin, end)
    static = query_static(IDENTITY, (*origin, float32(point["orientation"])), {end})[end]
    path = query_path(IDENTITY, origin, end)
    result = dict(tile=IDENTITY[:3], ground_ray=ray, static_clear=static["start_los"],
                  sample_count=sample_count, path=path, not_movement_authorization=True)
    if (ray == "terrain_below" and static["start_los"] and path["status"] == "complete"
            and report["vertical_los"] and report["target_vertical_los"]):
        command = [str(EXE), "--underground-move-fixture", *map(str, point["fixture"])]
        data = payload(point["fixture"], origin, end, source, native, path, report)
        actual = subprocess.run(command, cwd=ROOT, input=data, capture_output=True, text=True, timeout=20)
        expected = EXPECTED.replace("rejections=3", "rejections=6")
        if actual.returncode != 0 or actual.stdout != expected + "\n":
            raise ValueError("native underground fixture rejected: " + actual.stderr[:250])
        result.update(status="candidate_position_advanced", mutated_evidence_rejected=6,
                      replay_rejected=1, frozen_saved_scope=1, old_entity_scope_invalidated=1)
    else:
        result["status"] = "local_evidence_unavailable"
    if (files(NAV / "mmaps", 2) != HASHES or files(NAV / "vmaps", 66) != vmaps
            or hashlib.sha256(grid_path.read_bytes()).hexdigest() != digest
            or (NAV / MODERN.name).read_bytes() != MODERN.read_bytes()):
        raise ValueError("underground movement artifacts changed")
    print(json.dumps(result, sort_keys=True))


if __name__ == "__main__":
    main()
