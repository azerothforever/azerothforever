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


def parse_tile(value):
    try:
        mid, x, y = map(int, value.split(":"))
    except ValueError as exc:
        raise argparse.ArgumentTypeError("tile must be map:x:y") from exc
    if not 0 <= mid <= 65535 or not 0 <= x < 64 or not 0 <= y < 64:
        raise argparse.ArgumentTypeError("tile outside map bounds")
    return mid, x, y


def plan(content, map_id, max_tiles, budget_mib, completed, free_bytes, requested=None):
    verify(content)
    if not 1 <= max_tiles <= 32 or not 1 <= budget_mib <= 64:
        raise ValueError("use bounded batches: 1..32 tiles and 1..64 MiB")
    budget = min(budget_mib * MIB, max(0, free_bytes - RESERVE_BYTES))
    limit = min(max_tiles, budget // TILE_ALLOWANCE)
    if not limit:
        raise ValueError("insufficient free space after 1 GiB safety reserve")
    selected = []
    available = set()
    if requested is not None and (not requested or len(requested) > 32 or
                                  any(map_id is not None and item[0] != map_id for item in requested)):
        raise ValueError("invalid explicit tile selection or map filter conflict")
    for line in content.decode("utf-8").splitlines()[2:-1]:
        kind, map_text, wdt, x, y, root, obj0, obj1, tex, status = line.split("\t")
        if kind != "tile" or status != "root_reference":
            continue
        mid, tx, ty = map(int, (map_text, x, y))
        key = mid, tx, ty
        available.add(key)
        if ((map_id is not None and mid != map_id) or key in completed or
                (requested is not None and key not in requested)):
            continue
        selected.append({"map_id": mid, "tile_x": tx, "tile_y": ty, "wdt_id": int(wdt), "root_adt": int(root),
                         "output_name": f"{mid:03d}{ty:02d}{tx:02d}.map"})
    if requested is not None and not requested <= available:
        raise ValueError("explicit tile has no verified root reference")
    selected.sort(key=lambda tile: (tile["map_id"], tile["tile_y"], tile["tile_x"]))
    return selected[:limit]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--map-id", type=int)
    parser.add_argument("--tile", type=parse_tile, action="append")
    parser.add_argument("--max-tiles", type=int, default=8)
    parser.add_argument("--budget-mib", type=int, default=16)
    args = parser.parse_args()
    if args.manifest.stat().st_size > 2 * MIB:
        raise ValueError("inventory exceeds size limit")
    content = args.manifest.read_bytes()
    free = shutil.disk_usage(args.manifest.parent).free
    # A future verified output ledger supplies completed IDs; existing unverified artifacts are not skipped.
    requested = set(args.tile) if args.tile else None
    if requested is not None and len(requested) != len(args.tile):
        raise ValueError("duplicate explicit tile")
    result = plan(content, args.map_id, args.max_tiles, args.budget_mib, set(), free, requested)
    print(json.dumps({"build": 71619, "free_bytes": free, "reserved_bytes": RESERVE_BYTES,
                      "tile_allowance_bytes": TILE_ALLOWANCE, "tiles": result}, indent=2))


if __name__ == "__main__":
    main()
