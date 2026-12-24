"""Compare legacy SQL spawn candidates with verified local display headers; never authorize visibility."""
import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import re

from verify_display_asset_headers import load_headers, display_status, direct_status
from verify_display_catalog import load_catalogs
from verify_start_candidates import NUMBER, tile_for, float32
from verify_world_local_geometry import run, ROOT

BASE_SQL = ROOT / "data/sql/base/db_world"
RADIUS = 60.0
SCHEMAS = {
    "creature": ("guid id1 id2 id3 map zoneId areaId spawnMask phaseMask equipment_id "
                 "position_x position_y position_z orientation").split(),
    "gameobject": "guid id map zoneId areaId spawnMask phaseMask position_x position_y position_z orientation".split(),
    "creature_template_model": "CreatureID Idx CreatureDisplayID DisplayScale Probability VerifiedBuild".split(),
    "gameobject_template": "entry type displayId".split(),
}


def uint(value, limit=0xFFFFFFFF):
    if not re.fullmatch(r"[0-9]{1,10}", value) or int(value) > limit:
        raise ValueError("invalid unsigned legacy field")
    return int(value)


def real(value):
    if not re.fullmatch(NUMBER, value):
        raise ValueError("invalid legacy coordinate")
    return float32(value)


def rows(table, sql):
    if len(sql) > 32 * 1024 * 1024:
        raise ValueError("legacy SQL exceeds bound")
    schemas = re.findall(rf"(?m)^CREATE TABLE `{table}` \(\n([\s\S]*?)^\) ENGINE=", sql)
    columns = re.findall(r"(?m)^  `([^\x60]+)` ", schemas[0]) if len(schemas) == 1 else []
    prefix = SCHEMAS[table]
    if columns[:len(prefix)] != prefix:
        raise ValueError("unexpected legacy schema")
    active = False
    count = 0
    for line in sql.splitlines():
        if len(line) > 16384:
            raise ValueError("oversized SQL line")
        if not active:
            if line.startswith("INSERT INTO"):
                if line != f"INSERT INTO `{table}` VALUES":
                    raise ValueError("unexpected legacy INSERT")
                active = True
            elif line.startswith("("):
                raise ValueError("legacy row outside INSERT")
            continue
        if not line.startswith("(") or not line.endswith(("),", ");")):
            raise ValueError("malformed legacy INSERT row")
        parts = line[1:-2].split(",", len(prefix))
        if len(parts) < len(prefix):
            raise ValueError("truncated numeric prefix")
        if table == "creature_template_model":
            if len(parts) != 6:
                raise ValueError("unexpected model row")
        elif len(parts) != len(prefix) + 1 or not parts[-1]:
            raise ValueError("missing SQL tail")
        count += 1
        if count > 250000:
            raise ValueError("legacy row count outside bound")
        yield parts[:len(prefix)]
        active = line.endswith("),")
    if active or not count:
        raise ValueError("incomplete or empty legacy INSERT")


def load(table, directory=BASE_SQL):
    path = directory / (table + ".sql")
    if not 0 < path.stat().st_size <= 32 * 1024 * 1024:
        raise ValueError("legacy snapshot size outside bound")
    return rows(table, path.read_text(encoding="utf-8-sig"))


def spawns(table, source):
    seen = set()
    for fields in source:
        npc = table == "creature"
        guid = uint(fields[0])
        ids = tuple(uint(v) for v in fields[1:4 if npc else 2])
        offset = 4 if npc else 2
        mid, zone, area = (uint(v, 65535) for v in fields[offset:offset + 3])
        spawn, phase = uint(fields[offset + 3], 255), uint(fields[offset + 4])
        if npc:
            if not re.fullmatch(r"-?[0-9]{1,3}", fields[9]) or not -128 <= int(fields[9]) <= 127:
                raise ValueError("invalid equipment field")
        coords = tuple(real(v) for v in fields[offset + (6 if npc else 5):])
        if not guid or guid in seen or len(coords) != 4:
            raise ValueError("invalid or duplicate spawn")
        seen.add(guid)
        yield guid, ids, mid, zone, area, spawn, phase, coords


def templates(npc_source, go_source):
    npc, go = defaultdict(dict), {}
    for fields in npc_source:
        entry, idx, display = uint(fields[0]), uint(fields[1], 3), uint(fields[2])
        real(fields[3])
        real(fields[4])
        if fields[5] != "NULL":
            uint(fields[5], 65535)
        if not entry or idx in npc[entry]:
            raise ValueError("invalid or duplicate creature template model")
        npc[entry][idx] = display
    for entry, kind, display in go_source:
        entry, kind, display = uint(entry), uint(kind, 255), uint(display)
        if not entry or entry in go:
            raise ValueError("invalid or duplicate object template")
        go[entry] = kind, display
    return npc, go


def near(point, row):
    _, _, mid, zone, _, _, _, coords = row
    if mid != point["tile"][0] or math.dist(coords[:3], point["xyz"]) > RADIUS:
        return False
    try:
        return tuple(point["tile"]) == tile_for((mid, zone, *coords))
    except ValueError:
        return False


def count_rows(rows_by_kind, npc, go, catalogs, headers):
    displays, models, objects, _ = catalogs
    counters = {key: Counter() for key in ("entities", "npc_models", "go_direct", "go_creature",
                                           "go_alternate_values", "go_item_values", "raw_masks", "go_type")}
    for kind, row in rows_by_kind:
        _, ids, _, _, _, mask, phase, _ = row
        counters["entities"][kind] += 1
        counters["raw_masks"][f"{kind}:{mask}:{phase}"] += 1
        if kind == "creature":
            if not any(ids):
                counters["npc_models"]["no_nonzero_template"] += 1
            for entry in ids:
                if not entry:
                    continue
                if entry not in npc:
                    counters["npc_models"]["legacy_template_unresolved"] += 1
                else:
                    for display in npc[entry].values():
                        counters["npc_models"][display_status(display, displays, models, headers)] += 1
        else:
            entry, = ids
            if entry not in go:
                counters["go_direct"]["legacy_template_unresolved"] += 1
                continue
            obj_type, display = go[entry]
            counters["go_type"][obj_type] += 1
            if not display:
                counters["go_direct"]["nonpositive_display_reference"] += 1
            elif display not in objects:
                counters["go_direct"]["display_unresolved_partial"] += 1
            else:
                file, alt, creature, item = objects[display]
                counters["go_direct"][direct_status(file, headers)] += 1
                counters["go_creature"][display_status(creature, displays, models, headers)] += 1
                counters["go_alternate_values"][alt] += 1
                counters["go_item_values"]["positive" if item > 0 else "nonpositive"] += 1
    return {key: dict(value) for key, value in counters.items()}


def collect_candidates(points, npc_rows, go_rows):
    matches = [[] for _ in points]
    unique = {}
    source_counts = {}
    for kind, source in (("creature", npc_rows), ("gameobject", go_rows)):
        source_counts[kind] = 0
        for row in source:
            source_counts[kind] += 1
            for point, candidates in zip(points, matches):
                if near(point, row):
                    candidates.append((kind, row))
                    unique[kind, row[0]] = (kind, row)
    return matches, unique, source_counts


def analyze(points, npc_rows, go_rows, npc, go, catalogs, headers):
    matches, unique, source_counts = collect_candidates(points, npc_rows, go_rows)
    return dict(source_rows=source_counts, radius=RADIUS,
                points=[dict(point=point, summary=count_rows(candidates, npc, go, catalogs, headers))
                        for point, candidates in zip(points, matches)],
                unique=count_rows(unique.values(), npc, go, catalogs, headers),
                legacy_candidates_only=True, not_visibility_or_spawn_authorization=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    points = run(args.client, "verify_world_local_geometry.py")["points"]
    if (len(points) != 8 or len({tuple(p["tile"]) for p in points}) != 6
            or any(p["classification"] != "candidate_local_geometry_match" for p in points)):
        raise ValueError("incomplete verified starting geometry")
    catalogs = load_catalogs(args.client)
    headers = load_headers(args.client, catalogs)
    npc, go = templates(load("creature_template_model"), load("gameobject_template"))
    result = analyze(points, spawns("creature", load("creature")), spawns("gameobject", load("gameobject")),
                     npc, go, catalogs, headers)
    print(json.dumps(result, sort_keys=True))


if __name__ == "__main__":
    main()
