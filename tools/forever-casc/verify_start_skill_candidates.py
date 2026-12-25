"""Read immutable legacy starting skill/action snapshots and compare modern local evidence."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import subprocess

from verify_character_catalog import IDENTITIES, PROBE, ROOT, verify, verify_creation
from verify_skill_catalog import ABILITY, SKILL, read_abilities, read_skills
from verify_spell_catalog import NAME, EFFECT, load, read_names, read_effects
from verify_start_candidates import parse_legacy

BASE_SQL = ROOT / "data/sql/base/db_world"
SCHEMAS = {
    "playercreateinfo_skills": (("raceMask", "classMask", "skill", "rank", "comment"), (32, 32, 16, 16), 3),
    "playercreateinfo_action": (("race", "class", "button", "action", "type"), (8, 8, 16, 32, 16), 3),
    "playercreateinfo_spell_custom": (("racemask", "classmask", "Spell", "Note"), (32, 32, 32), 3),
    "playercreateinfo_cast_spell": (("raceMask", "classMask", "spell", "note"), (32, 32, 32), 3),
}
MAX_SQL = 64 * 1024
MAX_ROWS = 4096


def snapshot(table, sql):
    columns, widths, key_size = SCHEMAS[table]
    schemas = re.findall(rf"(?m)^CREATE TABLE `{table}` \(\n([\s\S]*?)^\) ENGINE=", sql)
    if len(sql) > MAX_SQL or len(schemas) != 1:
        raise ValueError("legacy snapshot schema or size differs")
    actual = tuple(re.findall(r"(?m)^  \x60([^\x60]+)\x60 ", schemas[0]))
    if actual != columns:
        raise ValueError("legacy snapshot columns differ")
    if sql.count(f"LOCK TABLES `{table}` WRITE;") != 1 or sql.count("UNLOCK TABLES;") != 1:
        raise ValueError("legacy snapshot dump boundary differs")

    numeric = ",".join(r"([0-9]{1,10})" for _ in widths)
    tail = r",(?:NULL|'(?:[^'\\]|\\.|'')*')" if len(columns) > len(widths) else ""
    pattern = re.compile(r"\(" + numeric + tail + r"\)([,;])")
    active = False
    inserts = 0
    result = []
    keys = set()
    for line in sql.splitlines():
        if len(line) > 2048:
            raise ValueError("legacy snapshot line exceeds bound")
        if not active:
            if line.startswith("INSERT INTO"):
                if line != f"INSERT INTO `{table}` VALUES" or inserts:
                    raise ValueError("unexpected legacy INSERT")
                inserts += 1
                active = True
            elif line.startswith("("):
                raise ValueError("legacy row outside INSERT")
            continue
        row = pattern.fullmatch(line)
        if not row:
            raise ValueError("malformed legacy numeric row")
        values = tuple(map(int, row.groups()[:-1]))
        key = values[:key_size]
        if any(value >= 1 << width for value, width in zip(values, widths)) or key in keys:
            raise ValueError("invalid or duplicate legacy row")
        if table == "playercreateinfo_action":
            if not (0 < values[0] <= 127 and 0 < values[1] <= 127 and values[2] < 144 and values[3] > 0
                    and values[4] in (0, 1, 32, 64, 65, 128)):
                raise ValueError("invalid legacy action")
        elif not values[2]:
            raise ValueError("zero legacy skill or spell")
        keys.add(key)
        result.append(values)
        if len(result) > MAX_ROWS:
            raise ValueError("legacy row count exceeds bound")
        active = row.groups()[-1] == ","
    if active or (not result and (inserts or table != "playercreateinfo_spell_custom")):
        raise ValueError("incomplete or unexpectedly empty legacy INSERT")
    return result


def read_sql(table, directory=BASE_SQL):
    path = directory / (table + ".sql")
    if path.is_symlink() or path.resolve() != path or not 0 < path.stat().st_size <= MAX_SQL:
        raise ValueError("unsafe legacy snapshot")
    return path.read_text(encoding="utf-8-sig")


def legacy_match(mask, identity):
    return not mask or (1 <= identity <= 32 and bool(mask & (1 << (identity - 1))))


def raw_bit(mask, bit, width):
    if not mask:
        return "zero"
    if mask == (1 << width) - 1:
        return "all_ones"
    if not 0 <= bit < width:
        return "unknown_bit"
    return "bit_set" if mask & (1 << bit) else "bit_clear"


def compare(target, race_bits, legacy, snapshots, skills, abilities, names, effects):
    pairs = set(target) & set(legacy)
    if not pairs:
        raise ValueError("no matching legacy and modern combinations")
    starting_skills = defaultdict(set)
    skill_status = Counter()
    source_status = Counter()
    effect_parents = {row[0] for row in effects.values()}
    by_spell = defaultdict(list)
    for row in abilities.values():
        by_spell[row[1]].append(row)
    for rm, cm, skill, _ in snapshots["playercreateinfo_skills"]:
        matched = sorted(pair for pair in pairs if legacy_match(rm, pair[0]) and legacy_match(cm, pair[1]))
        source_status["skill_rows_with_matched_pair" if matched else "skill_rows_without_matched_pair"] += 1
        for pair in matched:
            starting_skills[pair].add(skill)
            skill_status["readable_skill_id" if skill in skills else "not_in_readable_skill_catalog"] += 1

    spell_status = defaultdict(Counter)
    ability_status = Counter()
    raw_masks = defaultdict(Counter)
    pair_spells = set()
    pair_sources = defaultdict(set)

    def spell_evidence(pair, spell, source):
        text = "missing_name" if spell not in names else "empty_name" if not names[spell] else "named"
        effect = "effect" if spell in effect_parents else "missing_effect"
        spell_status[source][text + "_" + effect] += 1
        pair_spells.add((*pair, spell))
        pair_sources[source].add(pair)
        rows = by_spell[spell]
        if not rows:
            ability_status["no_readable_ability"] += 1
            return
        linked = tuple(row for row in rows if row[0] in starting_skills.get(pair, ()) and row[0] in skills)
        ability_status["ability_on_readable_legacy_skill" if linked else "ability_other_skill"] += 1
        for row in rows:
            raw_masks["class"][raw_bit(row[2], pair[1] - 1, 32)] += 1
            raw_masks["race"][raw_bit(row[5] | row[6] << 32, race_bits.get(pair[0], -1), 64)] += 1

    for race, cls, _, action, kind in snapshots["playercreateinfo_action"]:
        pair = (race, cls)
        if pair not in pairs:
            source_status["action_outside_matched_pairs"] += 1
        elif kind != 0:
            source_status["non_spell_action_in_matched_pairs"] += 1
        else:
            source_status["spell_action_in_matched_pairs"] += 1
            spell_evidence(pair, action, "action")
    for table, source in (("playercreateinfo_spell_custom", "custom"), ("playercreateinfo_cast_spell", "cast")):
        for rm, cm, spell in snapshots[table]:
            matched = sorted(pair for pair in pairs if legacy_match(rm, pair[0]) and legacy_match(cm, pair[1]))
            source_status[source + ("_rows_with_matched_pair" if matched else "_rows_without_matched_pair")] += 1
            for pair in matched:
                spell_evidence(pair, spell, source)

    return dict(modern_pairs=len(target), matched_legacy_pairs=len(pairs),
                modern_pairs_without_legacy=len(set(target) - set(legacy)),
                legacy_pairs_without_modern=len(set(legacy) - set(target)),
                legacy_snapshot_rows={table: len(rows) for table, rows in snapshots.items()},
                source_coverage=dict(source_status), skill_pair_rows=dict(skill_status),
                unique_pair_skills=sum(map(len, starting_skills.values())),
                pairs_with_start_skills=len(starting_skills),
                unique_pair_spell_candidates=len(pair_spells),
                spell_pair_rows={source: dict(counts) for source, counts in spell_status.items()},
                pairs_with_spell_source={source: len(values) for source, values in pair_sources.items()},
                ability_links=dict(ability_status),
                ability_mask_raw_bits={kind: dict(counts) for kind, counts in raw_masks.items()},
                not_skill_grant_or_spell_cast_authorization=True)


def character_inputs(client):
    outputs = []
    for file_id, *_ in IDENTITIES:
        proc = subprocess.run([str(PROBE), str(client), str(file_id)], cwd=ROOT,
                              capture_output=True, text=True, errors="strict", timeout=120)
        if proc.returncode or len(proc.stdout) > 1024 * 1024:
            raise ValueError("character catalog probe failed")
        outputs.append(proc.stdout)
    races, classes, base = verify(*outputs)
    race_rows, _, target = verify_creation(outputs[0], outputs[1], races, classes, base)
    return target, {race: bit for race, _, _, _, bit in race_rows}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    target, race_bits = character_inputs(args.client)
    legacy = parse_legacy(read_sql("playercreateinfo"))
    snapshots = {table: snapshot(table, read_sql(table)) for table in SCHEMAS}
    skills = read_skills(load(args.client, SKILL, 0))
    abilities = read_abilities(load(args.client, ABILITY))
    names = read_names(load(args.client, NAME))
    effects = read_effects(load(args.client, EFFECT))
    print(json.dumps(compare(target, race_bits, legacy, snapshots, skills, abilities, names, effects), sort_keys=True))


if __name__ == "__main__":
    main()
