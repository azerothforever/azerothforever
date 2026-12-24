#!/usr/bin/env python3
"""Read-only independent verification of the exact closure-bound raw tile output."""
import argparse
import collections
import hashlib
import json
from pathlib import Path

from run_map_batch import BASE
from verify_collision_plan import TILE, MODEL_KEYS, rows, parse as parse_plan, probe
from verify_object_inventory import manifest_tiles, parse as parse_objects, tokens
from verify_vmap_mixed import read_raw
from verify_vmap_wmo import raw_model
from verify_wmo_closure import closure, indices
from merge_vmap_tile import allocate_ids

PARENTS = {173791: (113164, 2, 3053, 13), 173792: (113174, 1, 324, 0),
           173794: (113167, 1, 416, 0), 173955: (113172, 1, 480, 0),
           340064: (113169, 2, 1739, 15)}
CAP = 64 * 1024 * 1024


def valid_id(value):
    return type(value) is int and 0 < value < 2**32


def validate_registry(registry):
    if set(registry) != {"tile", "reserved", "direct", "embedded"} or tuple(registry["tile"]) != TILE:
        raise ValueError("registry tile or fields mismatch")
    reserved = registry["reserved"]
    if (len(reserved) != 335 or reserved != sorted(set(reserved))
            or not all(map(valid_id, reserved))
            or not set(PARENTS) <= set(reserved)):
        raise ValueError("registry reserved IDs mismatch")
    direct = {}
    for row in registry["direct"]:
        if (set(row) != {"id", "model"} or not all(map(valid_id, row.values()))
                or row["id"] not in reserved or row["id"] in direct or row["id"] in PARENTS):
            raise ValueError("invalid direct registry record")
        direct[row["id"]] = row["model"]
    embedded = {}
    for row in registry["embedded"]:
        if (set(row) != {"parent", "index", "id", "model"} or row["parent"] not in PARENTS
                or not all(valid_id(row[k]) for k in ("parent", "id", "model"))):
            raise ValueError("invalid embedded registry record")
        key = row["parent"], row["index"]
        if key in embedded or type(row["index"]) is not int or not 0 <= row["index"] < 2048:
            raise ValueError("duplicate/invalid embedded source index")
        embedded[key] = row["id"], row["model"]
    if len(direct) != 282 or len(embedded) != 28:
        raise ValueError("registry instance count mismatch")
    if {k: v[0] for k, v in embedded.items()} != allocate_ids(set(reserved), embedded):
        raise ValueError("non-deterministic local embedded IDs")
    return direct, embedded


def verify(raw, client):
    if raw.resolve() != raw or raw.parent != BASE.resolve() or not raw.is_dir():
        raise ValueError("unsafe raw verification directory")
    total = 0
    for path in raw.iterdir():
        if (path.resolve() != path or not path.is_file() or path.is_symlink()
                or not (path.name in ("dir_bin", "registry.json") or path.suffix == ".xxx")):
            raise ValueError("unexpected raw verification artifact")
        total += path.stat().st_size
        if total > CAP:
            raise ValueError("raw output exceeds bound")
    registry = json.loads((raw / "registry.json").read_text(encoding="utf-8"))
    direct, embedded = validate_registry(registry)
    tile, placements, types = read_raw(raw)
    if tile != TILE or len(placements) != 315:
        raise ValueError("raw placement tile/count mismatch")
    expected = {uid: (1, model) for uid, model in direct.items()}
    expected.update({uid: (1, model) for uid, model in embedded.values()})
    expected.update({uid: (4, fields[0]) for uid, fields in PARENTS.items()})
    actual = {uid: (value[0][0], int(value[1][4:12], 16)) for uid, value in placements.items()}
    if actual != expected:
        raise ValueError("raw placement registry/model identity mismatch")
    manifest = BASE / "map-inventory-71619-v1.tsv"
    source = manifest_tiles(manifest.read_bytes())[TILE]
    objects = parse_objects(probe(client, source, "--object-inventory"), source)
    output = probe(client, source, "--collision-plan")
    plan = parse_plan(output, objects)
    proof = closure(output, objects)
    if not all(root["reference_closure_verified"] for root in proof["roots"]) or plan["blocked_parents"] != 2:
        raise ValueError("source closure differs")
    selected = {}
    for line in output.splitlines():
        if line.startswith("collision_closure_parent="):
            row = tokens(line)
            selected[int(row["collision_closure_parent"])] = indices(row["indices"], 2048)
    if any(index not in selected[parent] for parent, index in embedded):
        raise ValueError("unselected embedded placement")
    if collections.Counter(parent for parent, _ in embedded) != {
        parent: fields[3] for parent, fields in PARENTS.items() if fields[3]
    }:
        raise ValueError("embedded parent collision counts differ")
    model_rows = rows(output, "collision_plan_model", MODEL_KEYS)
    direct_counts = collections.Counter(direct.values())
    embedded_counts = collections.Counter(model for _, model in embedded.values())
    if (dict(direct_counts) != {m: r["direct"] for m, r in model_rows.items() if r["collision"] and r["direct"]}
            or dict(embedded_counts) != {m: r["embedded"] for m, r in model_rows.items() if r["collision"] and r["embedded"]}):
        raise ValueError("raw model source coverage mismatch")
    expected_wmo = {fields[0]: fields[1:3] for fields in PARENTS.values()}
    tris = 0
    for name, flags in types.items():
        root, groups = raw_model(raw / name, m2=flags == 1)
        triangles = sum(len(g[4]) // 3 for g in groups)
        if any(g[5] or g[6] for g in groups):
            raise ValueError("unexpected raw liquid data")
        if flags == 4 and (len(groups), triangles) != expected_wmo[int(name[4:12], 16)]:
            raise ValueError("WMO raw geometry accounting mismatch")
        tris += triangles
    return {"tile": list(TILE), "instances": len(placements), "direct": len(direct), "embedded": len(embedded),
            "wmo": len(PARENTS), "models": len(types), "triangles_unique_models": tris, "bytes": total,
            "dir_bin_sha256": hashlib.sha256((raw / "dir_bin").read_bytes()).hexdigest(),
            "registry_sha256": hashlib.sha256((raw / "registry.json").read_bytes()).hexdigest(),
            "complete_native_vmap": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raw", type=Path)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    print(json.dumps(verify(args.raw.absolute(), args.client), sort_keys=True))


if __name__ == "__main__":
    main()
