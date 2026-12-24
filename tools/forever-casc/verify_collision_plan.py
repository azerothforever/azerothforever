#!/usr/bin/env python3
"""Independently reconcile the bounded read-only collision plan, not a VMAP artifact."""
import argparse
import collections
import json
from pathlib import Path
import subprocess

from run_map_batch import BASE, PROBE, ROOT, coordinates, source_sample
from verify_object_inventory import manifest_tiles, parse as parse_objects, tokens, one
from verify_map_inventory import number

TILE = (1, 32, 37)
THIRD_TILE = (0, 31, 43)
SUMMARY = {"collision_plan_complete", "bytes", "direct", "direct_models", "direct_collision", "direct_empty",
           "parents", "roots", "groups", "retained", "skipped", "liquid_groups", "blocked_groups", "definitions",
           "selected", "selected_collision", "selected_empty", "model_union", "blocked_parents", "dry_candidate",
           "complete_vmap"}
ROOT_KEYS = {"collision_plan_root", "groups", "retained", "skipped", "liquid_groups", "blocked_groups", "bsp",
             "candidates", "declared_defs", "actual_defs", "sets", "retained_refs", "dry_candidate"}
GROUP_KEYS = {"collision_plan_group", "root", "skip", "bsp", "candidates", "nodes", "wide", "mpy2",
              "flags", "flags2", "has_liquid", "liquid_type", "legacy_dry", "blocked"}
PARENT_KEYS = {"collision_plan_parent", "root", "set", "parent_flags", "scale", "selected", "models", "collision",
               "empty", "child_flags", "blocked"}
MODEL_KEYS = {"collision_plan_model", "collision", "direct", "embedded"}


def rows(output, key, fields):
    found = {}
    for line in output.splitlines():
        if line.startswith(key + "="):
            parsed = tokens(line)
            if set(parsed) != fields:
                raise ValueError("invalid collision plan fields")
            values = {k: number(v) for k, v in parsed.items()}
            rid = values[key]
            if rid == 0 or rid in found:
                raise ValueError("duplicate/zero plan identity")
            found[rid] = values
    return found


def parse(output, objects):
    summary = one(output, "collision_plan_complete=")
    if set(summary) != SUMMARY or summary.pop("complete_vmap") != "false":
        raise ValueError("invalid collision plan summary")
    s = {k: number(v) for k, v in summary.items()}
    if s["collision_plan_complete"] != 1 or not 0 < s["bytes"] <= 512 * 1024 * 1024:
        raise ValueError("invalid complete plan or byte budget")
    roots = rows(output, "collision_plan_root", ROOT_KEYS)
    groups = rows(output, "collision_plan_group", GROUP_KEYS)
    parents = rows(output, "collision_plan_parent", PARENT_KEYS)
    models = rows(output, "collision_plan_model", MODEL_KEYS)
    if (len(roots) != s["roots"] or len(groups) != s["groups"] or len(parents) != s["parents"]
            or len(models) != s["model_union"] or s["direct"] != objects["m2_unique"]
            or s["direct_models"] != objects["m2_models"] or s["roots"] != objects["wmo_roots"]
            or s["parents"] != objects["wmo_unique"] or s["groups"] != objects["groups"]
            or s["definitions"] != objects["embedded_defs"] or s["direct"] + s["parents"] > 2048
            or s["parents"] > 32 or s["groups"] > 128 or s["definitions"] > 2048
            or s["selected"] > 2048 or s["model_union"] > 512):
        raise ValueError("plan totals or bounds mismatch")
    by_root = collections.defaultdict(list)
    for group in groups.values():
        root = group["root"]
        skip, wide, wet, legacy, blocked = (group[k] for k in ("skip", "wide", "has_liquid", "legacy_dry", "blocked"))
        if root not in roots or any(group[k] not in (0, 1) for k in ("skip", "wide", "mpy2", "has_liquid", "legacy_dry", "blocked")):
            raise ValueError("invalid group owner or flags")
        if legacy and (wet or group["liquid_type"] != 15):
            raise ValueError("invalid legacy dry classification")
        unsafe = wet or (group["liquid_type"] and not legacy) or not group["nodes"] or not group["bsp"] or wide or (group["flags2"] & 0x80)
        if blocked != int(not skip and bool(unsafe)):
            raise ValueError("group blocker mismatch")
        by_root[root].append(group)
    for rid, root in roots.items():
        observed = by_root[rid]
        kept = [g for g in observed if not g["skip"]]
        wet = sum(bool(g["has_liquid"] or (g["liquid_type"] and not g["legacy_dry"])) for g in kept)
        blocked = sum(g["blocked"] for g in kept)
        expected_root = objects["roots"][rid]
        if (not 0 < root["groups"] <= 64 or root["groups"] != len(observed) or
                root["groups"] != expected_root["groups"] or root["declared_defs"] != expected_root["embedded_defs"]
                or root["retained"] != len(kept) or root["skipped"] != len(observed) - len(kept)
                or root["liquid_groups"] != wet or root["blocked_groups"] != blocked
                or root["bsp"] != sum(g["bsp"] for g in kept) or root["candidates"] != sum(g["candidates"] for g in kept)
                or root["actual_defs"] > root["declared_defs"] or root["retained_refs"] > root["actual_defs"]
                or root["dry_candidate"] != int(bool(kept) and not blocked and root["actual_defs"] == root["declared_defs"])):
            raise ValueError("root group accounting mismatch")
    parent_roots = collections.Counter()
    for parent in parents.values():
        root = roots[parent["root"]]
        parent_roots[parent["root"]] += 1
        unsafe = (not root["dry_candidate"] or parent["child_flags"] & ~3 or parent["parent_flags"] & ~12
                  or ((parent["parent_flags"] & 4) and parent["scale"] != 1024))
        if (parent["selected"] != parent["collision"] + parent["empty"]
                or parent["models"] > parent["selected"] or parent["set"] >= root["sets"]
                or parent["blocked"] != int(bool(unsafe))):
            raise ValueError("parent model accounting mismatch")
    # JSON deserialization may stringify root IDs; the local parser uses integer IDs.
    if dict(parent_roots) != {rid: obj["instances"] for rid, obj in objects["roots"].items()}:
        raise ValueError("parent root multiplicity mismatch")
    for key in ("retained", "skipped", "liquid_groups", "blocked_groups"):
        if s[key] != sum(r[key] for r in roots.values()):
            raise ValueError("root total mismatch")
    for key, pkey in (("selected", "selected"), ("selected_collision", "collision"),
                      ("selected_empty", "empty"), ("blocked_parents", "blocked")):
        if s[key] != sum(p[pkey] for p in parents.values()):
            raise ValueError("parent total mismatch")
    if any(m["collision"] not in (0, 1) or not m["direct"] + m["embedded"] for m in models.values()):
        raise ValueError("invalid model usage")
    if (s["direct"] != sum(m["direct"] for m in models.values())
            or s["direct_models"] != sum(bool(m["direct"]) for m in models.values())
            or s["direct_collision"] != sum(m["direct"] for m in models.values() if m["collision"])
            or s["direct_empty"] != s["direct"] - s["direct_collision"]
            or s["selected"] != sum(m["embedded"] for m in models.values())
            or s["selected_collision"] != sum(m["embedded"] for m in models.values() if m["collision"])
            or s["dry_candidate"] != int(s["blocked_parents"] == 0)):
        raise ValueError("model totals mismatch")
    return dict(s, roots_detail=list(roots.values()), parents_detail=list(parents.values()), complete_vmap=False)


def probe(client, tile, mode):
    key = tile["map_id"], tile["tile_x"], tile["tile_y"]
    proc = subprocess.run([str(PROBE), str(client), "1349477", *map(str, key),
                           *map(str, coordinates(tile)), mode], cwd=ROOT, capture_output=True,
                          text=True, errors="replace", timeout=180)
    if proc.returncode not in (0, 3) or len(proc.stdout) > 2 * 1024 * 1024:
        raise ValueError(f"{mode} failed: {proc.stderr[:500]}")
    source_sample(proc.stdout, tile)
    return proc.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--third-tile", action="store_true")
    args = parser.parse_args()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve().parent != BASE.resolve() or manifest.stat().st_size > 2 * 1024 * 1024:
        raise ValueError("invalid inventory manifest")
    tile = manifest_tiles(manifest.read_bytes())[THIRD_TILE if args.third_tile else TILE]
    objects = parse_objects(probe(args.client, tile, "--object-inventory"), tile)
    plan = parse(probe(args.client, tile, "--collision-plan"), objects)
    print(json.dumps(plan, sort_keys=True))


if __name__ == "__main__":
    main()
