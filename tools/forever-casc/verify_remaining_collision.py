#!/usr/bin/env python3
"""Bounded read-only inventory and collision preflight for remaining start tiles."""
import argparse
import json
from pathlib import Path
import subprocess

from run_map_batch import BASE, ROOT, PROBE, coordinates, source_sample
from verify_object_inventory import MISMATCH_TILE, MULTILAYER_TILES, manifest_tiles, parse as parse_objects
from verify_collision_plan import GROUP_KEYS, parse as parse_plan, rows
from verify_wmo_closure import closure

EXPECTED = {
    (1, 30, 12): (782779, 784305, 784306, 784307),
    (1, 39, 33): (782779, 786440, 786441, 786442),
    MISMATCH_TILE: (775971, 777127, 777128, 777129),
}


def run(client, tile, mode, timeout):
    key = tuple(tile[k] for k in ("map_id", "tile_x", "tile_y"))
    proc = subprocess.run([str(PROBE), str(client), "1349477", *map(str, key),
                           *map(str, coordinates(tile)), mode], cwd=ROOT, capture_output=True,
                          text=True, errors="replace", timeout=timeout)
    if len(proc.stdout) > 2 * 1024**2 or len(proc.stderr) > 64 * 1024:
        raise ValueError("preflight output exceeds bound")
    source_sample(proc.stdout, tile)
    return proc


def reason(proc):
    return proc.stderr.strip()[-500:] or f"probe rejected input (exit {proc.returncode})"


def plan_result(proc, objects):
    if proc.returncode == 1:
        if "collision_plan_complete=1" in proc.stdout:
            raise ValueError("failed probe reported a complete plan")
        return {"status": "source_rejected", "reason": reason(proc), "complete_vmap": False}
    if proc.returncode not in (0, 3):
        raise ValueError("unexpected collision preflight status")
    plan = parse_plan(proc.stdout, objects)
    proof = closure(proc.stdout, objects)
    groups = rows(proc.stdout, "collision_plan_group", GROUP_KEYS)
    return {"status": "verified_read_only", "plan": plan, "closure": proof,
            "blocked_groups": [g for g in groups.values() if g["blocked"]],
            "complete_vmap": False}


def check_tile(client, key, tile):
    identity = tuple(tile[k] for k in ("wdt_id", "root_adt", "obj0_adt", "obj1_adt"))
    if identity != EXPECTED[key]:
        raise ValueError("unexpected remaining tile identity")
    reports = {"tile": key, "identity": identity, "complete_vmap": False}
    proc = run(client, tile, "--object-inventory", 90)
    if proc.returncode == 1 and "object_inventory_complete=" not in proc.stdout:
        return dict(reports, status="inventory_rejected", reason=reason(proc))
    inventory = parse_objects(proc.stdout, tile)
    complete = bool(inventory["object_inventory_complete"])
    if proc.returncode not in ((0, 3) if complete else (1,)):
        raise ValueError("inventory status differs from evidence")
    reports["inventory"] = inventory
    if not complete:
        return dict(reports, status="incomplete_inventory", reason=reason(proc))
    if key == MISMATCH_TILE:
        return dict(reports, status="inventory_only_source_height_mismatch")
    return dict(reports, **plan_result(run(client, tile, "--collision-plan", 180), inventory))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve() != manifest or manifest.stat().st_size > 2 * 1024**2:
        raise ValueError("unsafe manifest")
    keys = MULTILAYER_TILES + (MISMATCH_TILE,)
    tiles = manifest_tiles(manifest.read_bytes(), keys)
    reports = [check_tile(args.client, key, tiles[key]) for key in keys]
    print(json.dumps(dict(tiles=reports, complete_vmap=False, not_entry_authorization=True), sort_keys=True))


if __name__ == "__main__":
    main()
