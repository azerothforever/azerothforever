#!/usr/bin/env python3
"""Read-only verification of fifth-tile WMO legacy liquid candidates."""
import argparse
import json
from pathlib import Path

from run_map_batch import BASE
from verify_object_inventory import manifest_tiles, tokens, one
from verify_remaining_collision import run

KEY = (1, 30, 12)
EXPECTED = {111107: (14853, 4, 5, 18, 112), 111108: (14341, 4, 5, 19, 112),
            111109: (14341, 12, 8, 72, 240), 111112: (14341, 7, 10, 41, 240)}


def parse(output):
    summary = one(output, "legacy_wmo_liquid_inventory=")
    if summary != {"legacy_wmo_liquid_inventory": "1", "wet_groups": "4", "uniform_candidates": "4",
                   "selected_defs": "451", "source_bytes": "951572", "complete_vmap": "false",
                   "not_entry_authorization": "true"}:
        raise ValueError("fifth WMO liquid summary differs")
    groups = {}
    for line in output.splitlines():
        if not line.startswith("legacy_wmo_liquid_group="):
            continue
        row = tokens(line)
        group = int(row["legacy_wmo_liquid_group"])
        if group not in EXPECTED or group in groups:
            raise ValueError("missing, duplicate or unknown wet group")
        flags, x, y, wet, high = EXPECTED[group]
        codes = [wet] + [0] * 14 + [x * y - wet]
        expected = dict(legacy_wmo_liquid_group=group, root=111098, parent=138950, root_flags=0,
                        group_flags=flags, raw=15, dimensions=f"{x}x{y}", heights=(x+1)*(y+1),
                        wet_tiles=wet, high_flags=high, codes=",".join(map(str, codes)),
                        candidate_type=13, material=1, sound_bank=0, material_flags=1, LVF=0)
        if row != {k: str(v) for k, v in expected.items()}:
            raise ValueError("wet group evidence differs")
        groups[group] = expected
    if set(groups) != set(EXPECTED):
        raise ValueError("missing wet group")
    return dict(groups=groups, wet_tiles=sum(g["wet_tiles"] for g in groups.values()),
                selected_defs=451, complete_vmap=False, not_entry_authorization=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve() != manifest or manifest.stat().st_size > 2 * 1024**2:
        raise ValueError("unsafe manifest")
    tile = manifest_tiles(manifest.read_bytes(), (KEY,))[KEY]
    p = run(args.client, tile, "--wmo-legacy-liquid-inventory", 120)
    if p.returncode not in (0, 3):
        raise ValueError(f"probe failed: {p.stderr}")
    print(json.dumps(parse(p.stdout), sort_keys=True))


if __name__ == "__main__":
    main()
