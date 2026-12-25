"""Bounded real local movement geometry, not an authorization or a persisted position."""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import subprocess

from run_map_batch import BASE, NATIVE, ROOT
from verify_entity_static_evidence import TILES, query_static
from verify_entity_surface_evidence import classify, samples, MODERN_HASHES
from verify_entity_terrain_evidence import ground, load_grid, local, verify_samples, world_ray
from verify_entry_collision import files, MMAP_HASHES, SECOND_MMAP_HASHES, THIRD_MMAP_HASHES
from verify_modern_navigation import HASHES, FIFTH_HASHES
from verify_object_inventory import tokens
from verify_start_candidates import float32, root_index, tile_for, verified_artifacts
from verify_world_entry_candidates import BATCHES
from verify_world_local_geometry import run

NAV = {(0, 32, 48): (5442, MMAP_HASHES),
       (1, 32, 37): (2444, SECOND_MMAP_HASHES),
       (0, 31, 43): (4504, THIRD_MMAP_HASHES),
       (1, 39, 33): (5990, HASHES),
       (1, 30, 12): (5671, FIFTH_HASHES)}
SURFACE_COUNTS = {key: 3 if key == (0, 31, 43) else 1 for key in NAV}
UNDERGROUND = (0, 28, 28)
UNAVAILABLE = {"projection_unavailable", "path_unavailable", "nonground_path", "straight_path_unavailable",
               "nonground_straight_path", "path_length_outside_bound"}


def vector(text):
    value = tuple(map(float32, text.split(",")))
    if len(value) != 3:
        raise ValueError("invalid local path vector")
    return value


def within(identity, pos):
    try:
        return abs(pos[2]) <= 20000 and tile_for((identity[0], 0, *pos, 0.)) == identity[:3]
    except ValueError:
        return False


def parse_path(output, identity, start, end):
    if len(output) > 64*1024:
        raise ValueError("local path result exceeds bound")
    lines = output.splitlines()
    header = tokens(lines[0]) if lines else {}
    mid, tx, ty, wdt, root = identity
    fixed = dict(local_move_path="true", build="71619", map=str(mid), tile_x=str(tx), tile_y=str(ty),
                 wdt=str(wdt), root=str(root), polygons=str(4938 if identity[:3] == UNDERGROUND else NAV[identity[:3]][0]))
    if any(header.pop(key, None) != value for key, value in fixed.items()):
        raise ValueError("local path identity differs")
    if vector(header.pop("start", "")) != start or vector(header.pop("end", "")) != end:
        raise ValueError("local path source differs")
    status = header.pop("status", "")
    if status in UNAVAILABLE:
        if header or len(lines) != 1:
            raise ValueError("unexpected unavailable path fields")
        return dict(status=status)
    if status != "complete" or set(header) != {"start_projection", "end_projection", "start_distance", "end_distance",
                                                "path_polygons", "path_points", "length"}:
        raise ValueError("unexpected local path result")
    a, b = vector(header["start_projection"]), vector(header["end_projection"])
    da, db, length = (float(header[key]) for key in ("start_distance", "end_distance", "length"))
    pp, pn = int(header["path_polygons"]), int(header["path_points"])
    if (not all(map(math.isfinite, (da, db, length))) or not 0 <= da <= 2 or not 0 <= db <= 2
            or not 0 < length <= 10 or not 1 <= pp <= 256 or not 2 <= pn <= 256
            or abs(math.dist(start, a)-da) > .01 or abs(math.dist(end, b)-db) > .01 or len(lines) != pn+1
            or not within(identity, a) or not within(identity, b)):
        raise ValueError("local path projection or bounds differ")
    straight = []
    for line in lines[1:]:
        fields = tokens(line)
        if set(fields) != {"path_xyz"}:
            raise ValueError("unexpected path row")
        pos = vector(fields["path_xyz"])
        if not within(identity, pos):
            raise ValueError("path left verified tile")
        straight.append(pos)
    total = math.fsum(math.dist(p, q) for p, q in zip(straight, straight[1:]))
    if (math.dist(straight[0], a) >= .01 or math.dist(straight[-1], b) >= .01
            or abs(length-total) > .01 or length+.01 < math.dist(a, b)):
        raise ValueError("local straight path length or endpoints differ")
    return dict(status=status, start_projection=a, end_projection=b, start_distance=da, end_distance=db,
                path_polygons=pp, path_points=pn, length=length)


def query_path(identity, start, end):
    command = [str(NATIVE), "--local-move-path", *map(str, (*identity, *start, *end))]
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, check=True, timeout=30)
    return parse_path(result.stdout, identity, start, end)


def local_evidence(client, identity, point, square):
    start = tuple(map(float32, point["xyz"]))
    target_xy = float32(start[0]+4), float32(start[1]+3)
    if not within(identity, (*target_xy, start[2])):
        return dict(status="terrain_target_unavailable")
    end_ground = ground(square, *local(*target_xy, *identity[1:3]))
    end = (*target_xy, float32(end_ground["height"]))
    if not within(identity, end) or end_ground["hole"] or abs(end[2]-start[2]) > 2:
        return dict(status="terrain_target_unavailable")
    xy = {start[:2], end[:2]}
    source, native = samples(client, identity, xy)
    for p in (start, end):
        independent = ground(square, *local(*p[:2], *identity[1:3]))
        state = classify(p[2], source[p[:2]], native[p[:2]], independent, identity[:3] in MODERN_HASHES)
        if state == "surface_evidence_mismatch":
            raise ValueError("movement source/native terrain mismatch")
        if state != "near_surface":
            return dict(status="terrain_support_unavailable")
    count = verify_samples(client, identity, square, {(start, end)})
    orientation = float32(point["orientation"])
    static = query_static(identity, (*start, orientation), {end})[end]
    terrain = world_ray(square, identity, start, end)
    path = query_path(identity, start, end)
    report = dict(status=path["status"], path=path, static_clear=static["start_los"], ground_ray=terrain,
                  ray_sample_points=count, start=start, end=end, orientation=orientation,
                  source=[source[p[:2]] for p in (start, end)], native=[native[p[:2]] for p in (start, end)])
    if path["status"] == "complete":
        if any(abs(path[label][2]-native[p[:2]]["height"]) > 1.5
               for label, p in (("start_projection", start), ("end_projection", end))):
            report["status"] = "projection_ground_unavailable"
        elif not static["start_los"] or terrain == "terrain_crossing":
            report["status"] = "local_obstruction"
        elif terrain != "terrain_above":
            report["status"] = "terrain_ray_unavailable"
        else:
            report["status"] = "ready_for_state_fixture"
    return report


def select_surface_points(points):
    expected = dict(SURFACE_COUNTS)
    expected[UNDERGROUND] = 1
    identities = {(tuple(p["tile"]), tuple(map(float32, p["xyz"])), float32(p["orientation"])) for p in points}
    if (len(points) != 8 or len(identities) != len(points)
            or Counter(tuple(p["tile"]) for p in points) != expected
            or any(p["classification"] != "candidate_local_geometry_match"
                   or not within(tuple(p["tile"]), tuple(map(float32, p["xyz"]))) for p in points)):
        raise ValueError("incomplete verified entry geometry")
    return [p for p in points if tuple(p["tile"]) in NAV]

def collect(client):
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve() != manifest or not 0 < manifest.stat().st_size <= 2*1024**2:
        raise ValueError("unsafe source inventory")
    content = manifest.read_bytes()
    roots = root_index(content)
    paths = verified_artifacts(BATCHES, content)
    points = run(client, "verify_world_local_geometry.py", "--fixture")["points"]
    selected = select_surface_points(points)
    result = []
    for point in selected:
        key = tuple(point["tile"])
        identity = (*key, roots[key]["wdt_id"], roots[key]["root_adt"])
        directory = BASE / TILES[key][0]
        mmaps = files(directory / "mmaps", 2)
        vmaps = files(directory / "vmaps", TILES[key][2])
        if mmaps != NAV[key][1]:
            raise ValueError("local MMAP digest differs")
        square, path, digest = load_grid(identity, paths)
        evidence = local_evidence(client, identity, point, square)
        if (files(directory / "mmaps", 2) != mmaps or files(directory / "vmaps", TILES[key][2]) != vmaps
                or hashlib.sha256(path.read_bytes()).hexdigest() != digest):
            raise ValueError("local movement artifacts changed")
        result.append((point, identity, evidence))
    return result


def summary(result):
    reports = []
    for _, identity, e in result:
        row = {k: e[k] for k in ("status", "static_clear", "ground_ray", "ray_sample_points") if k in e}
        nav = e.get("path", {})
        row.update({k: nav[k] for k in ("path_polygons", "path_points", "length", "start_distance", "end_distance")
                    if k in nav})
        reports.append(dict(tile=identity[:3], **row))
    return dict(points=reports, counts=dict(Counter(r["status"] for r in reports)),
                not_movement_authorization=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    print(json.dumps(summary(collect(args.client)), sort_keys=True))


if __name__ == "__main__":
    main()
