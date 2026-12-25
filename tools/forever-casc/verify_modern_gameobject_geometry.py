"""Verify terrain and static rays at real modern GameObjects coordinates, not spawn permissions."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path

from run_map_batch import BASE
from verify_display_asset_headers import load_headers
from verify_display_catalog import load_catalogs
from verify_entity_static_evidence import TILES, query_static, counts_for
from verify_entity_surface_evidence import MODERN_HASHES, classify, samples
from verify_entity_terrain_evidence import ground, load_grid, local, verify_samples, world_ray
from verify_entry_collision import files
from verify_local_spawn_candidates import collect_candidates, load, spawns, templates
from verify_modern_creature_source import probe, OBJECTS
from verify_modern_gameobject_source import read_objects, local_records, legacy_pairs, nearby_pairs, map_tile, object_display
from verify_start_candidates import float32, root_index, verified_artifacts
from verify_world_entry_candidates import BATCHES
from verify_world_local_geometry import run


def matched(local_objects, legacy, go):
    modern = Counter()
    old = Counter()
    result = {}
    for ident, row, distance in legacy_pairs(local_objects, legacy):
        modern[ident] += 1
        old[row[0]] += 1
        template = go.get(row[1][0])
        if template is None or not template[1] or template[1] != local_objects[ident]["display"]:
            raise ValueError("nearby display correspondence differs")
        result[ident] = row, distance
    if (any(n != 1 for n in modern.values()) or any(n != 1 for n in old.values())
            or len(result) != 2):
        raise ValueError("legacy proximity evidence not unique")
    return result


def compare_surface(client, identity, square, xyz):
    xy = {p[:2] for p in xyz}
    source, native = samples(client, identity, xy)
    result = {}
    for p in xyz:
        independent = ground(square, *local(*p[:2], *identity[1:3]))
        status = classify(p[2], source[p[:2]], native[p[:2]], independent, identity[:3] in MODERN_HASHES)
        if status == "surface_evidence_mismatch":
            raise ValueError("GameObjects terrain evidence mismatch")
        result[p] = status
    return result


def ray_classes(square, identity, start, xyz, surface, evidence):
    location = evidence["location"]
    return (*counts_for(surface, evidence), world_ray(square, identity, start[:3], xyz),
            location[:3] if location else None)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve() != manifest or not 0 < manifest.stat().st_size <= 2 * 1024**2:
        raise ValueError("unsafe source inventory")
    content = manifest.read_bytes()
    roots = root_index(content)
    paths = verified_artifacts(BATCHES, content)
    points = run(args.client, "verify_world_local_geometry.py")["points"]
    if (len(points) != 8 or {tuple(p["tile"]) for p in points} != TILES.keys()
            or any(p["classification"] != "candidate_local_geometry_match" for p in points)):
        raise ValueError("incomplete verified starting geometry")
    modern = read_objects(probe(args.client, OBJECTS, 0))
    objects = local_records(points, modern, roots)
    nearby = nearby_pairs(points, objects)
    if len(objects) != 6 or len(nearby) != 4 or len({ident for _, ident in nearby}) != 2:
        raise ValueError("GameObjects proximity differs")
    _, legacy, _ = collect_candidates(points, [], spawns("gameobject", load("gameobject")))
    if len(legacy) != 239:
        raise ValueError("legacy candidates differ")
    _, go = templates(load("creature_template_model"), load("gameobject_template"))
    matches = matched(objects, legacy, go)
    if matches.keys() != {ident for _, ident in nearby}:
        raise ValueError("modern nearby set differs from legacy correspondence")
    catalogs = load_catalogs(args.client)
    headers = load_headers(args.client, catalogs)
    displays = Counter(object_display(obj, catalogs[2], headers) for obj in objects.values())
    if displays != {"m2_md21": 6}:
        raise ValueError("modern local display evidence changed")
    groups = defaultdict(set)
    for obj in objects.values():
        groups[map_tile(obj)].add(obj["pos"])
    for ident, (row, _) in matches.items():
        groups[map_tile(objects[ident])].add(row[-1][:3])
    grids, surfaces, identities = {}, {}, {}
    for key, xyz in groups.items():
        identity = (*key, roots[key]["wdt_id"], roots[key]["root_adt"])
        identities[key] = identity
        grids[key] = load_grid(identity, paths)
        surfaces.update({(key, p): status for p, status in
                         compare_surface(args.client, identity, grids[key][0], xyz).items()})
    modern_surface = Counter(surfaces[map_tile(obj), obj["pos"]] for obj in objects.values())
    matched_surface = Counter()
    for ident, (row, _) in matches.items():
        obj = objects[ident]
        key = map_tile(obj)
        matched_surface["same" if surfaces[key, obj["pos"]] == surfaces[key, row[-1][:3]] else "different"] += 1

    static_keys = {tuple(points[i]["tile"]) for i, _ in nearby}
    snapshots = {key: files(BASE / TILES[key][0] / "vmaps", TILES[key][2]) for key in static_keys}
    rays = defaultdict(set)
    grouped = defaultdict(set)
    for i, ident in nearby:
        key = tuple(points[i]["tile"])
        start = tuple(map(float32, points[i]["xyz"]))
        row, _ = matches[ident]
        if math.dist(start, row[-1][:3]) > 60:
            raise ValueError("legacy corresponding ray outside scope")
        grouped[i].add(ident)
        rays[key].update((start, p) for p in (objects[ident]["pos"], row[-1][:3]))
    sample_count = sum(verify_samples(args.client, identities[key], grids[key][0], pairs)
                       for key, pairs in rays.items())
    modern_counts, legacy_counts, comparison = Counter(), Counter(), Counter()
    for i, ids in grouped.items():
        point = points[i]
        key = tuple(point["tile"])
        start = (*map(float32, point["xyz"]), float32(point["orientation"]))
        xyz = {pos for ident in ids for pos in (objects[ident]["pos"], matches[ident][0][-1][:3])}
        native = query_static(identities[key], start, xyz)
        for ident in ids:
            obj = objects[ident]
            row, _ = matches[ident]
            new, old = obj["pos"], row[-1][:3]
            a = ray_classes(grids[key][0], identities[key], start, new, surfaces[key, new], native[new])
            b = ray_classes(grids[key][0], identities[key], start, old, surfaces[key, old], native[old])
            modern_counts.update(a[:-1])
            legacy_counts.update(b[:-1])
            comparison["same_classifications" if a == b else "different_classifications"] += 1
    if any(hashlib.sha256(path.read_bytes()).hexdigest() != digest for _, path, digest in grids.values()):
        raise ValueError("terrain artifacts changed")
    if any(files(BASE / TILES[key][0] / "vmaps", TILES[key][2]) != digest for key, digest in snapshots.items()):
        raise ValueError("static artifacts changed")
    print(json.dumps(dict(modern_surface=dict(modern_surface), matched_surface=dict(matched_surface),
                          modern_ray_counts=dict(modern_counts), legacy_ray_counts=dict(legacy_counts),
                          comparison=dict(comparison), modern_records=len(objects), matched_records=len(matches),
                          ray_pairs=len(nearby), verified_tiles=len(groups), ray_sample_points=sample_count,
                          display_headers=dict(displays), not_spawn_or_visibility_authorization=True), sort_keys=True))


if __name__ == "__main__":
    main()
