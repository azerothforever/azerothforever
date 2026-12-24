"""Strict verification of the local 71619 numeric map inventory TSV (not asset extraction)."""
from pathlib import Path
import argparse
import hashlib

COLUMNS = ("kind", "map_id", "wdt_id", "x", "y", "root_adt", "obj0_adt", "obj1_adt", "tex0_adt", "status")
MAP_STATUSES = {"wdt_metadata", "wdt_empty", "wdt_global_wmo_metadata", "unreadable_fields",
                "no_wdt_reference", "unreadable_or_unsupported_wdt"}


def fields(line):
    if not line.startswith("# "):
        raise ValueError("manifest metadata marker missing")
    tokens = [item.split("=", 1) for item in line[2:].split()]
    if any(len(item) != 2 for item in tokens) or len({item[0] for item in tokens}) != len(tokens):
        raise ValueError("invalid manifest metadata")
    return dict(tokens)


def number(value, limit=0xFFFFFFFF):
    if not value or not value.isascii() or not value.isdigit() or len(value) > 10:
        raise ValueError("invalid unsigned manifest number")
    result = int(value)
    if result > limit:
        raise ValueError("manifest number outside bound")
    return result


def verify(content):
    if not content or len(content) > 2 * 1024 * 1024:
        raise ValueError("manifest outside size bound")
    lines = content.decode("utf-8").splitlines()
    if len(lines) < 3:
        raise ValueError("truncated manifest")
    header, footer = fields(lines[0]), fields(lines[-1])
    if set(header) != {"target_build", "map_layout", "declared", "unavailable"} or header["target_build"] != "71619" or header["map_layout"] != "D43AFAC3":
        raise ValueError("unexpected inventory build/layout")
    if tuple(lines[1].split("\t")) != COLUMNS or set(footer) != {"complete", "map_rows", "tile_rows", "root_rows", "encrypted_unavailable"} or footer["complete"] != "1":
        raise ValueError("inventory missing exact header or completion marker")
    maps, tiles = {}, set()
    roots = 0
    for line in lines[2:-1]:
        row = line.split("\t")
        if len(row) != len(COLUMNS):
            raise ValueError("inventory field count")
        kind, map_id, wdt, x, y, root, obj0, obj1, tex, status = row
        map_id, wdt = number(map_id), number(wdt)
        if kind == "map":
            if map_id in maps or any((x, y, root, obj0, obj1, tex)) or status not in MAP_STATUSES:
                raise ValueError("invalid or duplicate map row")
            if (wdt == 0) != (status in {"unreadable_fields", "no_wdt_reference"}):
                raise ValueError("map status/WDT mismatch")
            maps[map_id] = wdt, status
        elif kind == "tile":
            if maps.get(map_id) != (wdt, "wdt_metadata"):
                raise ValueError("tile without matching readable WDT")
            coords = map_id, number(x, 63), number(y, 63)
            if coords in tiles:
                raise ValueError("duplicate tile")
            tiles.add(coords)
            root, obj0, obj1, tex = (number(v) for v in (root, obj0, obj1, tex))
            if (root > 0 and status != "root_reference") or (root == 0 and status != "missing_root_reference"):
                raise ValueError("inconsistent root status")
            roots += root != 0
        else:
            raise ValueError("unknown inventory row kind")
    unavailable = number(header["unavailable"])
    if (len(maps) != number(footer["map_rows"]) or len(tiles) != number(footer["tile_rows"]) or
        roots != number(footer["root_rows"]) or unavailable != number(footer["encrypted_unavailable"]) or
        len(maps) + unavailable != number(header["declared"])):
        raise ValueError("inventory count or encrypted accounting mismatch")
    return len(maps), len(tiles), roots, unavailable


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    path = parser.parse_args().manifest
    if path.stat().st_size > 2 * 1024 * 1024:
        raise ValueError("manifest outside size bound")
    content = path.read_bytes()
    maps, tiles, roots, unavailable = verify(content)
    print(f"71619 map inventory verified: maps={maps} tiles={tiles} roots={roots} encrypted_unavailable={unavailable}")
    print(f"sha256={hashlib.sha256(content).hexdigest()}")


if __name__ == "__main__":
    main()
