"""Plan a bounded MAPS-only batch from a verified local numeric inventory.
No extraction, overwrite, deletion or client mutation is performed here.
"""
from pathlib import Path
import argparse
import json
import shutil
from verify_map_inventory import verify

MIB = 1024 * 1024
RESERVE_BYTES = 1024 * MIB
# Conservative provisional MAPS-only allowance; real outputs must also be measured.
TILE_ALLOWANCE = 1 * MIB


def plan(content, map_id, max_tiles, budget_mib, completed, free_bytes):
    verify(content)
    if not 1 <= max_tiles <= 32 or not 1 <= budget_mib <= 64:
        raise ValueError("use bounded batches: 1..32 tiles and 1..64 MiB")
    budget = min(budget_mib * MIB, max(0, free_bytes - RESERVE_BYTES))
    limit = min(max_tiles, budget // TILE_ALLOWANCE)
    if not limit:
        raise ValueError("insufficient free space after 1 GiB safety reserve")
    selected = []
    for line in content.decode("utf-8").splitlines()[2:-1]:
        kind, map_text, wdt, x, y, root, obj0, obj1, tex, status = line.split("\t")
        if kind != "tile" or status != "root_reference":
            continue
        mid, tx, ty = map(int, (map_text, x, y))
        if map_id is not None and mid != map_id or (mid, tx, ty) in completed:
            continue
        selected.append({"map_id": mid, "tile_x": tx, "tile_y": ty, "wdt_id": int(wdt), "root_adt": int(root),
                         "output_name": f"{mid:03d}{ty:02d}{tx:02d}.map"})
    selected.sort(key=lambda tile: (tile["map_id"], tile["tile_y"], tile["tile_x"]))
    return selected[:limit]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--map-id", type=int)
    parser.add_argument("--max-tiles", type=int, default=8)
    parser.add_argument("--budget-mib", type=int, default=16)
    args = parser.parse_args()
    if args.manifest.stat().st_size > 2 * MIB:
        raise ValueError("inventory exceeds size limit")
    content = args.manifest.read_bytes()
    free = shutil.disk_usage(args.manifest.parent).free
    # A future verified output ledger supplies completed IDs; existing unverified artifacts are not skipped.
    result = plan(content, args.map_id, args.max_tiles, args.budget_mib, set(), free)
    print(json.dumps({"build": 71619, "free_bytes": free, "reserved_bytes": RESERVE_BYTES,
                      "tile_allowance_bytes": TILE_ALLOWANCE, "tiles": result}, indent=2))


if __name__ == "__main__":
    main()
