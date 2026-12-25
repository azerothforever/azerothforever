"""Read local client-side GameObjects sources; no server spawn or semantic authorization."""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import re
import struct

from run_map_batch import BASE
from verify_display_asset_headers import load_headers, direct_status
from verify_display_catalog import load_catalogs
from verify_local_spawn_candidates import collect_candidates, load, spawns, templates, uint
from verify_modern_creature_source import candidate_starts, probe, OBJECTS
from verify_start_candidates import root_index, tile_for

ROW = re.compile(r"gameObjectID=(\d+) owner=(\d+) display=(\d+) nameHex=([0-9a-f]+|-) "
                 r"posBits=(\d+,\d+,\d+) rotBits=(\d+,\d+,\d+,\d+) flags=(\d+) scaleBits=(\d+) "
                 r"type=(\d+) phaseUse=(\d+) phase=(\d+) phaseGroup=(\d+)")


def float_bits(text):
    value = struct.unpack("<f", struct.pack("<I", uint(text)))[0]
    if not math.isfinite(value):
        raise ValueError("nonfinite object value")
    return value


def parse_row(line):
    match = ROW.fullmatch(line)
    if not match:
        raise ValueError("malformed GameObjects row")
    ident, owner, display = map(uint, match.groups()[:3])
    if not ident or display > 0x7FFFFFFF or len(match[4]) > 1024:
        raise ValueError("invalid GameObjects ID or name bound")
    name = "" if match[4] == "-" else bytes.fromhex(match[4]).decode("utf-8")
    pos = tuple(map(float_bits, match[5].split(",")))
    rot = tuple(map(float_bits, match[6].split(",")))
    flags, kind, phase_use, phase, phase_group = map(uint, (match[7], *match.groups()[8:]))
    return ident, dict(owner=owner, display=display, name=name, pos=pos, rot=rot, scale=float_bits(match[8]),
                       flags=flags, kind=kind, phase_use=phase_use, phase=phase, phase_group=phase_group)


def read_objects(output):
    rows = {}
    for line in output.splitlines():
        if not line.startswith("gameObjectID="):
            continue
        ident, obj = parse_row(line)
        if ident in rows:
            raise ValueError("duplicate GameObjects ID")
        rows[ident] = obj
    if len(rows) != 1526 or min(rows) != 80 or max(rows) != 706263:
        raise ValueError("incomplete GameObjects coverage")
    return rows


def object_display(obj, catalog, headers):
    ident = obj["display"]
    if not ident:
        return "nonpositive_display"
    if ident not in catalog:
        return "display_unresolved"
    file, alt, creature, item = catalog[ident]
    if alt or creature > 0 or item > 0:
        return "alternate_unresolved"
    return direct_status(file, headers)


def map_tile(obj):
    try:
        return tile_for((obj["owner"], 0, *obj["pos"], 0.))
    except ValueError:
        return None


def local_records(points, modern, roots):
    local_tiles = {tuple(p["tile"]) for p in points}
    if not local_tiles <= roots.keys():
        raise ValueError("unverified starting tile")
    return {ident: obj for ident, obj in modern.items()
            if obj["owner"] in (0, 1) and map_tile(obj) in local_tiles}


def nearby_pairs(points, local):
    return {(i, ident) for i, p in enumerate(points) for ident, obj in local.items()
            if tuple(p["tile"]) == map_tile(obj) and math.dist(p["xyz"], obj["pos"]) <= 60}


def legacy_pairs(local, legacy):
    for _, row in legacy.values():
        key = tile_for((row[2], row[3], *row[-1]))
        for ident, obj in local.items():
            if map_tile(obj) != key:
                continue
            distance = math.dist(row[-1][:3], obj["pos"])
            if distance <= .25:
                yield ident, row, distance


def spatial(points, modern, legacy, go, roots, catalog, headers):
    local = local_records(points, modern, roots)
    nearby = nearby_pairs(points, local)
    pairs = Counter()
    modern_matches, legacy_matches = Counter(), Counter()
    distances = []
    for ident, row, distance in legacy_pairs(local, legacy):
        obj = local[ident]
        pairs["exact_xyz" if distance == 0 else "near_xyz"] += 1
        distances.append(round(distance, 6))
        modern_matches[ident] += 1
        legacy_matches[row[0]] += 1
        template = go.get(row[1][0])
        if template is None or not template[1] or not obj["display"]:
            pairs["display_unknown"] += 1
        elif template[1] == obj["display"]:
            pairs["same_raw_display"] += 1
        else:
            pairs["different_raw_display"] += 1
    return dict(local_tile_records=len(local), start_pairs=len(nearby), start_unique_records=len({r for _, r in nearby}),
                near_legacy_pairs=dict(pairs), modern_matched_records=len(modern_matches),
                legacy_matched_records=len(legacy_matches), modern_ambiguous=sum(n > 1 for n in modern_matches.values()),
                legacy_ambiguous=sum(n > 1 for n in legacy_matches.values()),
                matched_distances_m=sorted(distances),
                matched_near_start=len(modern_matches.keys() & {r for _, r in nearby}),
                matched_display=dict(Counter(object_display(local[i], catalog, headers) for i in modern_matches)),
                matched_raw_phase=dict(Counter("all_zero" if not any(local[i][k] for k in ("phase_use", "phase", "phase_group"))
                                               else "nonzero" for i in modern_matches)),
                local_display=dict(Counter(object_display(obj, catalog, headers) for obj in local.values())))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    modern = read_objects(probe(args.client, OBJECTS, 0))
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve() != manifest or not 0 < manifest.stat().st_size < 2 * 1024**2:
        raise ValueError("invalid map inventory path")
    content = manifest.read_bytes()
    roots = root_index(content)
    maps = {int(line.split("\t")[1]) for line in content.decode("utf-8").splitlines() if line.startswith("map\t")}
    points = candidate_starts(args.client)
    _, legacy, _ = collect_candidates(points, [], spawns("gameobject", load("gameobject")))
    if len(legacy) != 239:
        raise ValueError("legacy GO candidates differ")
    catalogs = load_catalogs(args.client)
    headers = load_headers(args.client, catalogs)
    _, go = templates(load("creature_template_model"), load("gameobject_template"))
    report = spatial(points, modern, legacy, go, roots, catalogs[2], headers)
    report.update(modern_records=len(modern), legacy_candidates=len(legacy),
                  unique_owners=len({obj["owner"] for obj in modern.values()}),
                  owner_in_readable_map=sum(obj["owner"] in maps for obj in modern.values()),
                  map0_or1=sum(obj["owner"] in (0, 1) for obj in modern.values()),
                  nonempty_names=sum(bool(obj["name"]) for obj in modern.values()),
                  raw_types=dict(Counter(obj["kind"] for obj in modern.values())),
                  raw_phase_values=dict(Counter("all_zero" if not any(obj[k] for k in ("phase_use", "phase", "phase_group"))
                                                else "nonzero" for obj in modern.values())),
                  all_display=dict(Counter(object_display(obj, catalogs[2], headers) for obj in modern.values())),
                  not_authoritative_spawn_or_cross_version_mapping=True)
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
