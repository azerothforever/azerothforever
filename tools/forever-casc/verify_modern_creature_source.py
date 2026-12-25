"""Bounded local Creature display relationships; legacy entry/name overlap is evidence only."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import subprocess

from verify_display_asset_headers import load_headers, display_status
from verify_display_catalog import load_catalogs, COUNTS
from verify_local_spawn_candidates import BASE_SQL, collect_candidates, load, spawns, templates, uint
from verify_start_candidates import float32
from verify_world_entry_candidates import BATCHES
from verify_world_local_geometry import run
from verify_character_catalog import PROBE, ROOT

CREATURE = (841631, "C9D6B6B3", "6E14C900", 190, 179, 11, 7, 1)
OBJECTS = (841620, "13C403A5", "44BD453C", 1526, 1526, 0, 0, 0)
ROW = re.compile(r"creatureID=(\d+) source=(\d+) nameHex=([0-9a-f]+|-) display0=(\d+) display1=(\d+) "
                 r"display2=(\d+) display3=(\d+)")
SQL_STRING = r"'(?:[^'\\]|\\.|'')*'"
SQL_NAME = re.compile(r"\(([0-9]+)(?:,[0-9]+){5},(" + SQL_STRING + r"),")
SQL_LOCALE = re.compile(r"\(([0-9]+),'([A-Za-z]{4})',(" + SQL_STRING + r"|NULL),")


def validate_header(output, identity):
    fid, table, layout, *counts = identity
    if (len(output) > 1024**2 or not re.search(rf"^build=71619 fileDataId={fid} bytes=\d+ format=WDC5$", output, re.M)
            or re.findall(r"^tableHash=0x([0-9A-F]+) layoutHash=0x([0-9A-F]+)$", output, re.M) != [(table, layout)]
            or re.findall(COUNTS, output, re.M) != [tuple(map(str, counts))]):
        raise ValueError("client catalog identity/coverage differs")


def read_creature(output):
    validate_header(output, CREATURE)
    result = {}
    for line in output.splitlines():
        if not line.startswith("creatureID="):
            continue
        match = ROW.fullmatch(line)
        if not match:
            raise ValueError("invalid creature row")
        ident, source = map(uint, match.groups()[:2])
        name_hex = match[3]
        if name_hex != "-" and not 0 < len(name_hex) <= 1024:
            raise ValueError("name bytes outside bound")
        name = "" if name_hex == "-" else bytes.fromhex(name_hex).decode("utf-8")
        displays = tuple(uint(x, 0x7FFFFFFF) for x in match.groups()[3:])
        if not ident or not source or ident in result:
            raise ValueError("invalid creature id")
        result[ident] = source, name, displays
    if len(result) != 180 or sum(ident != row[0] for ident, row in result.items()) != 1:
        raise ValueError("incomplete creature coverage")
    for source, name, displays in result.values():
        if result.get(source) != (source, name, displays):
            raise ValueError("creature copy differs")
    return {ident: (name, displays) for ident, (_, name, displays) in result.items()}


def unquote(value):
    if value == "NULL":
        return ""
    escaped = {"0": "\0", "b": "\b", "n": "\n", "r": "\r", "t": "\t", "Z": "\x1a",
               "'": "'", '"': '"', "\\": "\\", "%": "%", "_": "_"}
    def replace(match):
        if match[0] == "''":
            return "'"
        if match[1] not in escaped:
            raise ValueError("unsupported SQL escape")
        return escaped[match[1]]
    return re.sub(r"\\(.)|''", replace, value[1:-1])


def legacy_names(sql, locale=False):
    name = "creature_template_locale" if locale else "creature_template"
    fields = ["entry", "locale", "Name"] if locale else [
        "entry", "difficulty_entry_1", "difficulty_entry_2", "difficulty_entry_3", "KillCredit1", "KillCredit2", "name"]
    schema = re.findall(rf"(?m)^CREATE TABLE `{name}` \(\n([\s\S]*?)^\) ENGINE=", sql)
    if (len(sql) > 32 * 1024**2 or len(schema) != 1
            or re.findall(r"(?m)^  `([^\x60]+)` ", schema[0])[:len(fields)] != fields):
        raise ValueError("legacy name schema differs")
    active = False
    result = {}
    seen = set()
    for line in sql.splitlines():
        if len(line) > 16384:
            raise ValueError("oversized legacy row")
        if not active:
            if line.startswith("INSERT INTO"):
                if line != f"INSERT INTO `{name}` VALUES":
                    raise ValueError("invalid legacy INSERT")
                active = True
            elif line.startswith("("):
                raise ValueError("legacy row outside INSERT")
            continue
        match = (SQL_LOCALE if locale else SQL_NAME).match(line)
        if not match or not line.endswith(("),", ");")) or len(seen) >= 250000:
            raise ValueError("invalid legacy name row")
        ident = uint(match[1])
        key = (ident, match[2]) if locale else ident
        if not ident or key in seen:
            raise ValueError("duplicate legacy name")
        seen.add(key)
        if not locale or match[2] == "zhCN":
            result[ident] = unquote(match[3] if locale else match[2])
        active = line.endswith("),")
    if active or not seen:
        raise ValueError("incomplete legacy name table")
    return result, len(seen)


def read_names(table, locale=False):
    path = BASE_SQL / (table + ".sql")
    if path.resolve() != path or not 0 < path.stat().st_size <= 32 * 1024**2:
        raise ValueError("invalid legacy name file")
    return legacy_names(path.read_text(encoding="utf-8-sig"), locale)


def compare(entries, names, cn_names, modern, legacy_models, catalogs, headers):
    counts = Counter()
    links = Counter()
    source_links = Counter()
    for name, ids in modern.values():
        source_links.update(display_status(i, catalogs[0], catalogs[1], headers) for i in ids if i)
    for ident in entries:
        if ident not in modern:
            counts["not_in_readable_creature"] += 1
            continue
        name, ids = modern[ident]
        if not name:
            counts["empty_modern_name"] += 1
        elif name == names.get(ident):
            counts["exact_legacy_name"] += 1
        elif name == cn_names.get(ident):
            counts["exact_zhCN_name"] += 1
        else:
            counts["name_not_confirmed"] += 1
        legacy_ids = set(legacy_models.get(ident, {}).values()) - {0}
        modern_ids = set(ids) - {0}
        if not modern_ids:
            counts["no_modern_display"] += 1
        elif legacy_ids == modern_ids:
            counts["equal_display_sets"] += 1
        elif legacy_ids & modern_ids:
            counts["overlap_display_sets"] += 1
        else:
            counts["disjoint_display_sets"] += 1
        links.update(display_status(i, catalogs[0], catalogs[1], headers) for i in modern_ids)
    return dict(candidate_entry_count=len(entries), candidate_status=dict(counts), candidate_display_links=dict(links),
                all_modern_display_slots=dict(source_links), not_authoritative_cross_version_mapping=True)


def probe(client, identity, code):
    result = subprocess.run([str(PROBE), str(client), str(identity[0])], cwd=ROOT, capture_output=True,
                            text=True, errors="replace", timeout=120)
    if result.returncode != code:
        raise ValueError("unexpected probe return code")
    validate_header(result.stdout, identity)
    return result.stdout


def candidate_starts(client):
    source = run(client, "verify_start_candidates.py",
                 *(v for batch in BATCHES for v in ("--batch-name", batch)))["points"]
    if len(source) != 8 or any(p["status"] != "source_terrain_compared" for p in source):
        raise ValueError("incomplete candidate starts")
    return [dict(tile=(p["map_id"], p["tile_x"], p["tile_y"]), xyz=tuple(map(float32, p["legacy_xyz"])))
              for p in source]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    modern = read_creature(probe(args.client, CREATURE, 3))
    probe(args.client, OBJECTS, 0)
    points = candidate_starts(args.client)
    _, unique, _ = collect_candidates(points, spawns("creature", load("creature")), [])
    if len(unique) != 274:
        raise ValueError("candidate NPC count differs")
    entries = {entry for _, row in unique.values() for entry in row[1] if entry}
    names, name_rows = read_names("creature_template")
    cn, locale_rows = read_names("creature_template_locale", True)
    models, _ = templates(load("creature_template_model"), load("gameobject_template"))
    catalogs = load_catalogs(args.client)
    headers = load_headers(args.client, catalogs)
    summary = compare(entries, names, cn, modern, models, catalogs, headers)
    summary.update(modern_readable_rows=len(modern), modern_nonempty_names=sum(bool(v[0]) for v in modern.values()),
                   legacy_template_rows=name_rows, legacy_locale_rows=locale_rows, legacy_zhCN_rows=len(cn),
                   modern_go_metadata_readable=OBJECTS[4], legacy_npc_candidates=len(unique))
    print(json.dumps(summary, sort_keys=True))


if __name__ == "__main__":
    main()
