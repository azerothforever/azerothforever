"""Verify experimental static collision rays, not actual gameplay visibility."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import subprocess

from run_map_batch import BASE, NATIVE, ROOT
from verify_dry_collision_tile import vertical_mesh_hits
from verify_entity_surface_evidence import classify, independent_samples, samples, MODERN_HASHES
from verify_entity_candidate_adapter import display, entity_row, evaluate
from verify_display_asset_headers import load_catalogs, load_headers
from verify_entity_terrain_evidence import load_grid, verify_samples, world_ray
from verify_entry_collision import files
from verify_local_spawn_candidates import collect_candidates, load, spawns, templates
from verify_object_inventory import tokens
from verify_sixth_wmo_bounds import internal, local_point, KEY
from verify_start_candidates import float32, root_index, tile_for, verified_artifacts
from verify_vmap_mixed import read_raw
from verify_vmap_wmo import raw_model
from verify_world_entry_candidates import BATCHES
from verify_world_local_geometry import run

TILES = {
    (0, 32, 48): ("mmap-tile-0-32-48", 4469, 232),
    (1, 32, 37): ("start-collision-1-32-37-native", 315, 90),
    (0, 31, 43): ("start-collision-0-31-43-native", 985, 131),
    (1, 39, 33): ("start-collision-1-39-33-modern-mmap", 544, 164),
    (1, 30, 12): ("start-collision-1-30-12-modern-mmap", 617, 97),
    KEY: ("start-collision-0-28-28-modern-mmap", 479, 66),
}


def vector(text, size):
    result = tuple(map(float32, text.split(",")))
    if len(result) != size:
        raise ValueError("incorrect coordinate field size")
    return result


def optional_height(value, lower, upper):
    if value == "none":
        return None
    result = float32(value)
    if not lower <= result <= upper:
        raise ValueError("static height outside bounded ray")
    return result


def location(value):
    if value == "none":
        return None
    parts = value.split(",")
    if len(parts) != 4:
        raise ValueError("malformed WMO location evidence")
    parent, root, group = map(int, parts[:3])
    if not (0 < parent <= 0xFFFFFFFF and -1 <= root <= 0x7FFFFFFF and 0 <= group <= 0xFFFFFFFF):
        raise ValueError("invalid WMO location identity")
    return parent, root, group, float32(parts[3])


def parse_static(output, identity, start, xyz):
    if len(output) > 1024 * 1024 or not 1 <= len(xyz) <= 512:
        raise ValueError("static evidence bound")
    lines = output.splitlines()
    header = tokens(lines[0]) if lines else {}
    mid, tx, ty, wdt, root = identity
    expected = dict(static_samples="true", build="71619", map=str(mid), tile_x=str(tx), tile_y=str(ty),
                    wdt=str(wdt), root=str(root), instances=str(TILES[identity[:3]][1]), count=str(len(xyz)))
    if "start" not in header or vector(header.pop("start"), 4) != start or header != expected:
        raise ValueError("static sample origin or tile identity differs")
    result = {}
    for line in lines[1:]:
        row = tokens(line)
        if set(row) != {"static_xyz", "floor", "ceiling", "location", "vertical_los", "start_los"}:
            raise ValueError("invalid static evidence row")
        point = vector(row["static_xyz"], 3)
        if point not in xyz or point in result or any(row[k] not in ("0", "1") for k in ("vertical_los", "start_los")):
            raise ValueError("unexpected static point or flags")
        z = point[2]
        result[point] = dict(floor=optional_height(row["floor"], z - 2.001, z + .501),
                             ceiling=optional_height(row["ceiling"], z + .499, z + 10.001),
                             location=location(row["location"]), vertical_los=row["vertical_los"] == "1",
                             start_los=row["start_los"] == "1")
    if result.keys() != xyz:
        raise ValueError("incomplete static sample coverage")
    return result


def query_static(identity, start, xyz):
    cmd = [str(NATIVE), "--static-samples", *map(str, (*identity, *start))]
    data = "".join(" ".join(map(str, point)) + "\n" for point in sorted(xyz))
    result = subprocess.run(cmd, cwd=ROOT, input=data, text=True, capture_output=True, check=True, timeout=120)
    return parse_static(result.stdout, identity, start, xyz)


def counts_for(surface, evidence):
    return (surface, "static_floor_hit" if evidence["floor"] is not None else "no_static_floor_hit",
            "static_ceiling_hit" if evidence["ceiling"] is not None else "no_static_ceiling_hit",
            "wmo_location" if evidence["location"] else "no_wmo_location",
            "vertical_clear" if evidence["vertical_los"] else "vertical_blocked",
            "start_static_clear" if evidence["start_los"] else "start_static_blocked")


def sixth_group():
    directory = BASE / "start-collision-0-28-28-raw"
    tile, placements, _ = read_raw(directory)
    fields, name, _ = placements[85944]
    if tile != KEY or fields[-4:] != (0., .5, 0., 1.):
        raise ValueError("sixth raw model transform differs")
    root, groups = raw_model(directory / name)
    group = next(g for g in groups if g[1] == 1490)
    if root != 712:
        raise ValueError("sixth raw group identity differs")
    return fields, group


def group_projection(point, native, fields, group):
    local = local_point(internal(point), fields[3:6], fields[6:9], fields[-1])
    heights = [h + fields[5] for _, h in vertical_mesh_hits(group, local)]
    z = point[2]
    down = [h for h in heights if z - 2 <= h <= z + .5]
    up = [h for h in heights if z + .5 <= h <= z + 10]

    def compare(hits, actual, choose):
        if not hits:
            return "no_raw_group_hit"
        if actual is not None and abs(actual - choose(hits)) < .01:
            return "agrees_with_group_hit"
        return "raw_group_hit_not_confirmed"

    loc = native["location"]
    known_location = loc is not None and loc[:3] == (85944, 712, 1490)
    below = [h for h in heights if h <= z + .5]
    if known_location:
        location_status = ("raw_group_location_agrees" if below and abs(loc[3] - max(below)) < .01
                           else "raw_group_location_not_confirmed")
    else:
        location_status = "other_or_no_wmo_location"
    return dict(down=compare(down, native["floor"], max), up=compare(up, native["ceiling"], min),
                location=location_status)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--terrain", action="store_true", help="also verify independent terrain rays")
    parser.add_argument("--candidate-state", action="store_true", help="compare actual local evidence with C++ state")
    args = parser.parse_args()
    if args.candidate_state and not args.terrain:
        parser.error("--candidate-state requires --terrain")
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve() != manifest or not 0 < manifest.stat().st_size <= 2 * 1024**2:
        raise ValueError("unsafe source inventory")
    content = manifest.read_bytes()
    roots = root_index(content)
    paths = verified_artifacts(BATCHES, content)
    snapshots = {key: files(BASE / folder / "vmaps", count) for key, (folder, _, count) in TILES.items()}
    points = run(args.client, "verify_world_local_geometry.py", *(("--fixture",) if args.candidate_state else ()))["points"]
    if (len(points) != 8 or {tuple(p["tile"]) for p in points} != TILES.keys()
            or any(p["classification"] != "candidate_local_geometry_match" for p in points)):
        raise ValueError("incomplete verified entry geometry")
    matches, unique, _ = collect_candidates(points, spawns("creature", load("creature")),
                                           spawns("gameobject", load("gameobject")))
    if len(unique) != 513:
        raise ValueError("unexpected candidate snapshot")
    display_by_entity = {}
    if args.candidate_state:
        catalogs = load_catalogs(args.client)
        headers = load_headers(args.client, catalogs)
        npc, go = templates(load("creature_template_model"), load("gameobject_template"))
        display_by_entity = {(kind, row[0]): display(kind, row, npc, go, catalogs, headers)
                             for kind, row in unique.values()}
    grouped = defaultdict(list)
    for kind, row in unique.values():
        _, _, mid, zone, _, _, _, coords = row
        grouped[tile_for((mid, zone, *coords))].append((kind, row))
    surfaces = {}
    for key, candidates in grouped.items():
        identity = (*key, roots[key]["wdt_id"], roots[key]["root_adt"])
        xy = {row[-1][:2] for _, row in candidates}
        src, native = samples(args.client, identity, xy)
        independent = independent_samples(identity, paths, xy)
        for kind, row in candidates:
            x, y, z, _ = row[-1]
            surfaces[kind, row[0]] = classify(z, src[x, y], native[x, y], independent[x, y], key in MODERN_HASHES)
    terrain = {}
    if args.terrain:
        pairs = defaultdict(set)
        for point, candidates in zip(points, matches):
            key = tuple(point["tile"])
            start = tuple(map(float32, point["xyz"]))
            pairs[key].update((start, row[-1][:3]) for _, row in candidates)
        for key, tile_pairs in pairs.items():
            identity = (*key, roots[key]["wdt_id"], roots[key]["root_adt"])
            square, path, digest = load_grid(identity, paths)
            count = verify_samples(args.client, identity, square, tile_pairs)
            terrain[key] = square, path, digest, count
    fields, group = sixth_group()
    reports, overall, per_entity = [], Counter(), defaultdict(set)
    assessed, candidate_displays = Counter(), Counter()
    for point, candidates in zip(points, matches):
        key = tuple(point["tile"])
        identity = (*key, roots[key]["wdt_id"], roots[key]["root_adt"])
        start = (*map(float32, point["xyz"]), float32(point["orientation"]))
        xyz = {row[-1][:3] for _, row in candidates}
        native = query_static(identity, start, xyz)
        count, by_kind, raw = Counter(), defaultdict(Counter), defaultdict(Counter)
        entity_rows = []
        for kind, row in candidates:
            evidence = native[row[-1][:3]]
            surface = surfaces[kind, row[0]]
            statuses = counts_for(surface, evidence)
            if args.terrain:
                terrain_status = world_ray(terrain[key][0], identity, start[:3], row[-1][:3])
                statuses += (terrain_status, statuses[-1] + "/" + terrain_status)
            if args.candidate_state:
                reference = display_by_entity[kind, row[0]]
                entity_rows.append(entity_row(kind, row, evidence["start_los"], terrain_status, reference))
                candidate_displays[reference[-1]] += 1
            count.update(statuses)
            by_kind[kind].update(statuses)
            per_entity[kind, row[0]].add(evidence["start_los"])
            if key == KEY:
                for category, result in group_projection(row[-1][:3], evidence, fields, group).items():
                    raw[category][result] += 1
        if args.candidate_state:
            assessed.update(evaluate(point, identity, entity_rows))
        overall.update(count)
        reports.append(dict(tile=key, orientation=start[3], entities=len(candidates), unique_xyz=len(xyz),
                            counts=dict(count), kinds={k: dict(v) for k, v in by_kind.items()},
                            group_projection={k: dict(v) for k, v in raw.items()}))
    if any(files(BASE / folder / "vmaps", count) != snapshots[key] for key, (folder, _, count) in TILES.items()):
        raise ValueError("verified native static artifacts changed")
    if any(hashlib.sha256(path.read_bytes()).hexdigest() != digest for _, path, digest, _ in terrain.values()):
        raise ValueError("terrain artifacts changed")
    unique_los = Counter("mixed" if len(results) == 2 else "clear_only" if True in results else "blocked_only"
                         for results in per_entity.values())
    if args.candidate_state and (sum(assessed.values()) != 675 or assessed["obstructed"] != 55
            or assessed["below"] != 1 or assessed["unavailable"] != 1
            or assessed["candidate_match"] + assessed["display_unresolved"] != 618):
        raise ValueError("candidate state aggregate differs from D4c")
    print(json.dumps(dict(candidate_state=dict(assessed), display_pairs=dict(candidate_displays),
                          unique_entities=len(unique), point_entity_pairs=sum(len(c) for c in matches),
                          unique_los=dict(unique_los), pair_counts=dict(overall), points=reports,
                          native_static_only=not args.terrain, terrain_sample_points=sum(v[3] for v in terrain.values()), not_spawn_or_visibility_authorization=True), sort_keys=True))


if __name__ == "__main__":
    main()
