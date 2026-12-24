"""Compare source/native terrain at legacy entity locations; surface evidence only."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess

from run_map_batch import BASE, PROBE, NATIVE, ROOT
from verify_entry_collision import verify_pilot
from verify_local_spawn_candidates import collect_candidates, load, spawns
from verify_map import inspect
from verify_modern_terrain import parse, sample
from verify_start_candidates import float32, root_index, tile_for, verified_artifacts
from verify_start_liquid import world_to_cell
from verify_world_entry_candidates import BATCHES
from verify_world_local_geometry import run

MODERN_HASHES = {
    (1, 39, 33): "47ae9079417f8ae5c7857112e5bfd641a4e1765df5db80ad7f8077523f8843cd",
    (1, 30, 12): "25fe91c2903ed4538378874a2b8f6992f05d8d33ed9c49701fa1cc94b9a63190",
    (0, 28, 28): "08ab5d581aac6314a202502e7edf6de1cedb8d8d5057278b1225ac1d0a31b562",
}
ROW = re.compile(r"surface_xy=([^ ,]+),([^ ,]+) height=([^ ]+) area=([0-9]+) hole=([01])")


def parse_samples(output, identity, xy, native=False):
    if len(output) > 1024 * 1024 or not 1 <= len(xy) <= 512:
        raise ValueError("surface samples outside bound")
    lines = output.splitlines()
    label = "native_surface_samples" if native else "surface_samples"
    mid, tx, ty, wdt, root = identity
    header = f"{label}=true build=71619 map={mid} tile_x={tx} tile_y={ty} wdt={wdt} root={root} count={len(xy)}"
    found = [line for line in lines if line.startswith(label + "=")]
    if found != [header]:
        raise ValueError("surface sample identity differs")
    result = {}
    for line in lines[lines.index(header) + 1:]:
        match = ROW.fullmatch(line)
        if not match:
            raise ValueError("malformed surface sample row")
        point = tuple(map(float32, match.groups()[:2]))
        height = float32(match[3])
        area, hole = int(match[4]), bool(int(match[5]))
        if (point not in xy or point in result or not 0 <= area <= 0xFFFFFFFF
                or (height == -100000.0 and (not native or not hole))):
            raise ValueError("invalid surface sample evidence")
        result[point] = dict(height=height, area=area, hole=hole)
    if result.keys() != xy:
        raise ValueError("incomplete surface sample coverage")
    return result


def classify(z, source, native, independent, modern):
    if (source["area"] != native["area"] or native["area"] != independent["area"]
            or source["hole"] != native["hole"] or native["hole"] != independent["hole"]
            or abs(source["height"] - independent["height"]) >= .05):
        return "surface_evidence_mismatch"
    if not modern and native["hole"]:
        if native["height"] != -100000.0:
            return "surface_evidence_mismatch"
    elif abs(native["height"] - source["height"]) >= .05 or native["height"] == -100000.0:
        return "surface_evidence_mismatch"
    if source["hole"]:
        return "surface_hole"
    delta = z - source["height"]
    if abs(delta) <= 1.0:
        return "near_surface"
    return "above_surface" if delta > 0 else "below_surface"


def samples(client, identity, xy):
    ident = list(map(str, identity))
    data = "".join(f"{x} {y}\n" for x, y in sorted(xy))
    cmd = [str(PROBE), str(client), "1349477", *ident[:3], "--surface-samples"]
    result = subprocess.run(cmd, cwd=ROOT, input=data, text=True, capture_output=True, timeout=120)
    if result.returncode not in (0, 3):
        raise ValueError(f"source sample batch failed: {result.stderr[:250]}")
    source = parse_samples(result.stdout, identity, xy)
    cmd = [str(NATIVE), "--surface-samples", *ident]
    result = subprocess.run(cmd, cwd=ROOT, input=data, text=True, capture_output=True, timeout=120, check=True)
    return source, parse_samples(result.stdout, identity, xy, native=True)


def independent_samples(identity, paths, xy):
    key = identity[:3]
    if key in MODERN_HASHES:
        path = BASE / ("modern-%d-%d-%d.mterrain" % key)
        if path.resolve() != path or not 0 < path.stat().st_size <= 8 * 1024**2:
            raise ValueError("unsafe modern artifact")
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != MODERN_HASHES[key]:
            raise ValueError("modern artifact hash differs")
        cells, _, _ = parse(data, identity)
        return {p: sample(cells, *world_to_cell(*p, *key[1:])) for p in xy}
    path = paths[key]
    if path.resolve() != path or not 0 < path.stat().st_size <= 1024 * 1024:
        raise ValueError("unsafe legacy map artifact")

    def read(p):
        row = inspect(path, *key[1:], *p)
        return {field: row["sample_" + field] for field in ("height", "area", "hole")}

    return {p: read(p) for p in xy}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    verify_pilot()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve() != manifest or not 0 < manifest.stat().st_size <= 2 * 1024**2:
        raise ValueError("unsafe source inventory")
    content = manifest.read_bytes()
    roots = root_index(content)
    paths = verified_artifacts(BATCHES, content)
    report = run(args.client, "verify_start_candidates.py",
                 *(value for batch in BATCHES for value in ("--batch-name", batch)))
    raw_points = report["points"]
    if len(raw_points) != 8 or any(p["status"] != "source_terrain_compared" for p in raw_points):
        raise ValueError("starting candidates unavailable")
    points = [dict(tile=(p["map_id"], p["tile_x"], p["tile_y"]), xyz=p["legacy_xyz"],
                   orientation=p["legacy_orientation"]) for p in raw_points]
    if len({p["tile"] for p in points}) != 6:
        raise ValueError("starting tile count differs")
    for point, raw in zip(points, raw_points):
        if ((raw["wdt_id"], raw["root_adt"]) != (roots[point["tile"]]["wdt_id"], roots[point["tile"]]["root_adt"])
                or tile_for((raw["map_id"], raw["legacy_zone"], *point["xyz"], point["orientation"])) != point["tile"]):
            raise ValueError("source start identity differs")
    _, unique, source_counts = collect_candidates(points, spawns("creature", load("creature")),
                                                  spawns("gameobject", load("gameobject")))
    groups = defaultdict(list)
    for kind, row in unique.values():
        _, _, mid, zone, _, _, _, coords = row
        groups[tile_for((mid, zone, *coords))].append((kind, coords))
    if len(groups) != 6 or len(unique) != 513:
        raise ValueError("legacy candidate snapshot differs from P5-D3")
    totals = Counter()
    per_tile = []
    for key, candidates in sorted(groups.items()):
        identity = (*key, roots[key]["wdt_id"], roots[key]["root_adt"])
        xy = {coords[:2] for _, coords in candidates}
        source, native = samples(args.client, identity, xy)
        independent = independent_samples(identity, paths, xy)
        counts = Counter()
        kinds = defaultdict(Counter)
        for kind, (x, y, z, _) in candidates:
            status = classify(z, source[x, y], native[x, y], independent[x, y], key in MODERN_HASHES)
            counts[status] += 1
            kinds[kind][status] += 1
        totals.update(counts)
        per_tile.append(dict(tile=key, xy=len(xy), entities=len(candidates), counts=dict(counts),
                             kinds={kind: dict(count) for kind, count in kinds.items()}))
    print(json.dumps(dict(source_rows=source_counts, entities=len(unique), tiles=per_tile, totals=dict(totals),
                          surface_only=True, not_spawn_visibility_or_underground_authorization=True),
                     sort_keys=True))


if __name__ == "__main__":
    main()
