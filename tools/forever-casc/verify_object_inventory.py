#!/usr/bin/env python3
"""Bounded independent check of local start tile object inventory; no asset output."""
import argparse
import json
from pathlib import Path
import subprocess

from run_map_batch import BASE, ROOT, PROBE, coordinates, source_sample
from verify_map_inventory import verify, number

TILES = ((0, 32, 48), (0, 31, 43), (1, 32, 37))
MULTILAYER_TILES = ((1, 30, 12), (1, 39, 33))
MISMATCH_TILE = (0, 28, 28)
SUMMARY = {"object_inventory_complete", "obj0", "obj1", "m2_source", "m2_unique", "m2_duplicates", "m2_models",
           "wmo_source", "wmo_unique", "wmo_duplicates", "wmo_roots", "readable_roots", "groups", "embedded_defs",
           "unsupported_placement_flags", "nonunit_scaled", "complete_vmap"}
ROOT_FIELDS = {"object_inventory_root", "instances", "groups", "group_refs", "unique_refs", "lod_slots", "num_lod",
               "embedded_defs", "doodad_sets", "root_flags", "mods", "modd", "modi", "refs_complete"}


def tokens(line):
    pairs = [token.split("=", 1) for token in line.split()]
    if any(len(pair) != 2 for pair in pairs) or len({pair[0] for pair in pairs}) != len(pairs):
        raise ValueError("invalid inventory token")
    return dict(pairs)


def one(output, prefix):
    rows = [tokens(row) for row in output.splitlines() if row.startswith(prefix)]
    if len(rows) != 1:
        raise ValueError("missing or duplicate inventory row")
    return rows[0]


def parse(output, tile):
    source_sample(output, tile)
    metadata = one(output, "mapId=")
    row = one(output, "object_inventory_complete=")
    if set(row) != SUMMARY or row.pop("complete_vmap") != "false":
        raise ValueError("invalid inventory summary")
    data = {k: number(v) for k, v in row.items()}
    if (data["obj0"], data["obj1"]) != (tile["obj0_adt"], tile["obj1_adt"]) or (
        number(metadata["obj0Adt"]), number(metadata["obj1Adt"])) != (data["obj0"], data["obj1"]):
        raise ValueError("object ADT identity mismatch")
    if not data["obj0"] or not data["obj1"] or data["obj0"] == data["obj1"]:
        raise ValueError("invalid source identities")
    if (data["m2_source"] != data["m2_unique"] + data["m2_duplicates"] or
            data["wmo_source"] != data["wmo_unique"] + data["wmo_duplicates"] or
            data["m2_source"] + data["wmo_source"] > 16384 or
            data["m2_models"] + data["wmo_roots"] > 4096 or
            not bool(data["m2_models"]) == bool(data["m2_unique"]) or
            data["m2_models"] > data["m2_unique"] or data["wmo_roots"] > data["wmo_unique"] or
            data["unsupported_placement_flags"] > data["wmo_unique"] or data["nonunit_scaled"] > data["wmo_unique"]):
        raise ValueError("inconsistent source/unique/duplicate counts")
    roots = {}
    complete = True
    instances = groups = definitions = readable = 0
    for line in output.splitlines():
        if line.startswith("object_inventory_root="):
            fields = tokens(line)
            if set(fields) != ROOT_FIELDS:
                raise ValueError("invalid root inventory fields")
            root = {k: number(v) for k, v in fields.items()}
            rid = root["object_inventory_root"]
            if (any(root[k] not in (0, 1) for k in ("mods", "modd", "modi", "refs_complete")) or
                    root["unique_refs"] > root["group_refs"] or root["group_refs"] > root["groups"] or
                    root["refs_complete"] != int(root["unique_refs"] == root["group_refs"] == root["groups"])):
                raise ValueError("inconsistent WMO root references")
            groups += root["groups"]
            definitions += root["embedded_defs"]
            readable += 1
            complete &= bool(root["refs_complete"])
        elif line.startswith("object_inventory_root_error="):
            fields = tokens(line.split(" reason=", 1)[0])
            rid = number(fields["object_inventory_root_error"])
            root = {"instances": number(fields["instances"]), "readable": False}
            complete = False
        else:
            continue
        if not rid or rid in roots or not root["instances"]:
            raise ValueError("duplicate/invalid root identity")
        instances += root["instances"]
        roots[rid] = root
    if (len(roots) != data["wmo_roots"] or instances != data["wmo_unique"] or groups != data["groups"] or
            definitions != data["embedded_defs"] or readable != data["readable_roots"] or
            int(complete) != data["object_inventory_complete"]):
        raise ValueError("root accounting mismatch")
    return {"map": tile["map_id"], "tile_x": tile["tile_x"], "tile_y": tile["tile_y"], **data,
            "roots": roots, "complete_vmap": False}


def manifest_tiles(content, keys=TILES):
    if not keys or not set(keys) <= set(TILES + MULTILAYER_TILES + (MISMATCH_TILE,)):
        raise ValueError("unplanned tile inventory")
    verify(content)
    result = {}
    for line in content.decode("utf-8").splitlines()[2:-1]:
        kind, mid, wdt, x, y, root, obj0, obj1, _, status = line.split("\t")
        if kind == "tile" and status == "root_reference" and (int(mid), int(x), int(y)) in keys:
            result[int(mid), int(x), int(y)] = dict(map_id=int(mid), tile_x=int(x), tile_y=int(y),
                wdt_id=int(wdt), root_adt=int(root), obj0_adt=int(obj0), obj1_adt=int(obj1))
    if set(result) != set(keys):
        raise ValueError("required tile identity unavailable")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve().parent != BASE.resolve() or manifest.stat().st_size > 2 * 1024 * 1024:
        raise ValueError("invalid local inventory path")
    tiles = manifest_tiles(manifest.read_bytes())
    results = []
    for key in TILES:
        tile = tiles[key]
        result = subprocess.run([str(PROBE), str(args.client), "1349477", *map(str, key),
                                 *map(str, coordinates(tile)), "--object-inventory"],
                                cwd=ROOT, text=True, errors="replace", capture_output=True, timeout=90)
        if len(result.stdout) > 2 * 1024 * 1024:
            raise ValueError("object inventory output exceeds bound")
        parsed = parse(result.stdout, tile)
        if result.returncode not in ((0, 3) if parsed["object_inventory_complete"] else (1,)):
            raise ValueError("probe status does not match inventory completeness")
        results.append(parsed)
    new = [item for item in results[1:] if item["object_inventory_complete"]]
    # Reading groups and collision children drives cost more than the number of root headers.
    preferred = min(new, key=lambda item: (item["groups"], item["embedded_defs"], item["m2_models"], item["wmo_roots"])) if new else None
    print(json.dumps({"tiles": results, "preferred_next": [preferred[k] for k in ("map", "tile_x", "tile_y")]
                      if preferred else None, "complete_vmap": False}, sort_keys=True))


if __name__ == "__main__":
    main()
