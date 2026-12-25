"""Cross-check real 71619 loadout items and raw restriction evidence; never grant inventory."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re

from verify_item_catalog import ITEM, ITEM_EFFECT, LINK, read_items, read_item_effects, read_links
from verify_item_sparse_catalog import SPARSE, read_sparse, read_fields
from verify_skill_catalog import SKILL, read_skills
from verify_spell_catalog import NAME, EFFECT, rows, load, read_names, read_effects
from verify_start_skill_candidates import character_inputs, raw_bit, read_sql

LOADOUT = (1344281, "E00A47FB", "713CE8BB", 123, 114, 9, 1, 0)
LOADOUT_ITEM = (1302846, "65C39BA7", "C7A1862", 846, 846, 0, 0, 0)


def read_loadouts(output, identity=LOADOUT):
    loadouts = rows(output, identity, "loadoutID", ("class", "purpose", "context", "unknown",
                                                     "raceMaskLow", "raceMaskHigh"))
    for cls, purpose, context, unknown, low, high in loadouts.values():
        if (not -128 <= cls <= 127 or not 0 <= context <= 255
                or not all(-(1 << 31) <= v < (1 << 31) for v in (purpose, unknown))
                or not 0 <= low <= 0xFFFFFFFF or not 0 <= high <= 0xFFFFFFFF):
            raise ValueError("CharacterLoadout field outside verified width")
    return loadouts


def read_loadout_items(output, identity=LOADOUT_ITEM):
    items = rows(output, identity, "loadoutItemID", ("loadout", "item"))
    if any(not 0 < loadout <= 65535 or not 0 < item <= 0xFFFFFFFF for loadout, item in items.values()):
        raise ValueError("CharacterLoadoutItem reference outside verified range")
    return items


def read_legacy_items(sql):
    table = "playercreateinfo_item"
    schema = re.findall(r"(?m)^CREATE TABLE `playercreateinfo_item` \(\n([\s\S]*?)^\) ENGINE=", sql)
    if len(schema) != 1 or len(sql) > 65536:
        raise ValueError("legacy item snapshot schema or size differs")
    columns = re.findall(r"(?m)^  `([^\x60]+)` ", schema[0])
    if columns != ["race", "class", "itemid", "amount", "Note"]:
        raise ValueError("legacy item schema differs")
    if sql.count(f"LOCK TABLES `{table}` WRITE;") != 1 or sql.count("UNLOCK TABLES;") != 1:
        raise ValueError("legacy item snapshot boundary differs")

    blocks = re.findall(r"(?m)^INSERT INTO `playercreateinfo_item` VALUES\n([\s\S]*?)\);$", sql)
    if len(blocks) != 1 or sql.count("INSERT INTO") != 1:
        raise ValueError("legacy item snapshot INSERT differs")
    lines = (blocks[0] + ");").splitlines()
    if not 1 <= len(lines) <= 1024:
        raise ValueError("legacy item snapshot count outside bound")
    pattern = re.compile(r"\((\d{1,3}),(\d{1,3}),(\d{1,10}),(-?\d{1,10}),"
                         r"(?:NULL|'(?:[^'\\]|\\.|'')*')\)([,;])")
    records = {}
    for i, line in enumerate(lines):
        match = pattern.fullmatch(line)
        if not match or match[5] != (";" if i == len(lines) - 1 else ","):
            raise ValueError("malformed legacy item row")
        race, cls, item, amount = map(int, match.groups()[:4])
        key = (race, cls, item)
        if (not 0 <= race <= 32 or not 0 <= cls <= 32 or not 0 < item <= 0xFFFFFFFF
                or not -1 <= amount < (1 << 31) or not amount or key in records):
            raise ValueError("invalid legacy item row")
        records[key] = amount
    return records


def compare(target, race_bits, loadouts, loadout_items, items, facts, effects, effect_links,
            skills, spell_names, spell_effects, legacy):
    classes = {cls for _, cls in target}
    candidate = {key for key, row in loadouts.items() if row[0] in classes and row[1] == 9}
    by_loadout = defaultdict(list)
    by_item = defaultdict(list)
    for _, (loadout, item) in loadout_items.items():
        by_loadout[loadout].append(item)
    for _, (item, effect) in effect_links.items():
        by_item[item].append(effect)
    spell_parents = {row[0] for row in spell_effects.values()}

    def status(item):
        if item not in items:
            return "no_readable_item"
        if item not in facts:
            return "no_readable_sparse"
        return ("readable_both" if items[item][2] == facts[item][3]["inventory"]
                else "inventory_differs")

    def summarize(links):
        coverage = Counter(status(item) for _, item in links)
        needed_skill = Counter()
        needed_spell = Counter()
        item_effects = Counter()
        quest_refs = 0
        for _, item in links:
            linked = by_item.get(item, ())
            item_effects["readable_links" if linked else "no_readable_links"] += 1
            for effect in linked:
                item_effects["readable_effect_rows" if effect in effects else "unresolved_effect_rows"] += 1
            if item not in facts:
                continue
            row = facts[item][3]
            skill, spell = row["skill"], row["requiredAbility"]
            needed_skill["zero" if not skill else "readable" if skill in skills else "unresolved"] += 1
            needed_spell["zero" if not spell else "readable_name_and_effect" if
                         spell_names.get(spell, 0) and spell in spell_parents else "unresolved"] += 1
            quest_refs += row["startQuest"] > 0
        return dict(rows=len(links), unique_items=len({item for _, item in links}), item_coverage=dict(coverage),
                    effect_coverage=dict(item_effects), required_skill=dict(needed_skill),
                    required_ability=dict(needed_spell), positive_start_quest_rows=quest_refs)

    all_links = list(loadout_items.values())
    candidate_links = [row for row in all_links if row[0] in candidate]
    raw_loadout_race = Counter()
    raw_item_class = Counter()
    raw_item_race = Counter()
    pair_groups = set()
    pair_item_rows = 0
    for loadout in candidate:
        cls, _, _, _, low, high = loadouts[loadout]
        for race, pair_class in target:
            if cls != pair_class:
                continue
            pair_groups.add((race, cls, loadout))
            bit = race_bits.get(race, -1)
            raw_loadout_race[raw_bit(low | high << 32, bit, 64)] += 1
            for item in by_loadout[loadout]:
                pair_item_rows += 1
                if item not in facts:
                    continue
                row = facts[item][3]
                raw_item_class[raw_bit(row["classMask"], cls - 1, 16)] += 1
                raw_item_race[raw_bit(row["race0"] | row["race1"] << 32, bit, 64)] += 1

    legacy_pairs = 0
    for (race, cls, _), amount in legacy.items():
        legacy_pairs += sum((not race or race == r) and (not cls or cls == c) for r, c in target)
    return dict(modern_pairs=len(target), readable_loadouts=len(loadouts), candidate_loadouts=len(candidate),
                candidate_classes=len({loadouts[key][0] for key in candidate}),
                loadout_links_unresolved=sum(loadout not in loadouts for loadout, _ in all_links),
                duplicate_loadout_item_rows=len(all_links) - len(set(all_links)),
                all_loadout_items=summarize(all_links), candidate_loadout_items=summarize(candidate_links),
                candidate_pair_groups=len(pair_groups), pairs_with_candidate_group=len({row[:2] for row in pair_groups}),
                candidate_pair_item_rows=pair_item_rows, raw_loadout_race_bits=dict(raw_loadout_race),
                raw_item_class_bits=dict(raw_item_class), raw_item_race_bits=dict(raw_item_race),
                legacy_custom_rows=len(legacy), legacy_custom_negative_rows=sum(amount < 0 for amount in legacy.values()),
                legacy_custom_matching_modern_pair_rows=legacy_pairs,
                unreadable_loadout_groups=LOADOUT[5], not_loadout_selection_or_item_grant_authorization=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    target, race_bits = character_inputs(args.client)
    loadouts = read_loadouts(load(args.client, LOADOUT))
    loadout_items = read_loadout_items(load(args.client, LOADOUT_ITEM, 0))
    items = read_items(load(args.client, ITEM))
    output = load(args.client, SPARSE)
    facts = read_fields(output, read_sparse(output))
    effects = read_item_effects(load(args.client, ITEM_EFFECT))
    links = read_links(load(args.client, LINK))
    skills = read_skills(load(args.client, SKILL, 0))
    names = read_names(load(args.client, NAME))
    spell_effects = read_effects(load(args.client, EFFECT))
    legacy = read_legacy_items(read_sql("playercreateinfo_item"))
    print(json.dumps(compare(target, race_bits, loadouts, loadout_items, items, facts, effects, links,
                             skills, names, spell_effects, legacy), sort_keys=True))


if __name__ == "__main__":
    main()
