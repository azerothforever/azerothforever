"""Verify modern skill-line and spell relationships; raw masks are not permissions."""
import argparse
from collections import Counter
import json
from pathlib import Path

from verify_spell_catalog import NAME, EFFECT, rows, load, read_names, read_effects

SKILL = (1240935, "B53DC9D6", "6763217C", 154, 154, 0, 0, 0)
ABILITY = (1266278, "FF4446F6", "224F7EA0", 7855, 7846, 9, 9, 0)
RACE_COLUMN = "abilityRaceColumn compression=4 offset=132 size=5 packedOffset=68 width=5 array=2"


def read_skills(output, identity=SKILL):
    skills = rows(output, identity, "skillLineID", ("parent", "spellBook"))
    if any(not 0 < key < (1 << 12) or not 0 <= parent <= 0xFFFFFFFF
           or not -(1 << 31) <= book < (1 << 31) for key, (parent, book) in skills.items()):
        raise ValueError("SkillLine fields outside verified types")
    return skills


def read_abilities(output, identity=ABILITY):
    columns = [line for line in output.splitlines() if line.startswith("abilityRaceColumn ")]
    if columns != [RACE_COLUMN]:
        raise ValueError("unverified SkillLineAbility race mask layout")
    abilities = rows(output, identity, "skillAbilityID",
                     ("skill", "spell", "classMask", "acquire", "rank", "race0", "race1"))
    for key, (skill, spell, class_mask, acquire, rank, race0, race1) in abilities.items():
        if (not 0 < key < (1 << 16) or not 0 < skill <= 65535 or not -(1 << 31) <= spell < (1 << 31)
                or not 0 <= class_mask <= 0xFFFFFFFF or not -(1 << 31) <= acquire < (1 << 31)
                or not -(1 << 15) <= rank < (1 << 15)
                or not all(0 <= race <= 0xFFFFFFFF for race in (race0, race1))):
            raise ValueError("SkillLineAbility fields outside verified types")
    return abilities


def verify(skills, abilities, names, effects):
    spell_effects = {row[0] for row in effects.values()}

    def name_status(spell):
        if spell <= 0:
            return "zero" if not spell else "negative"
        if spell not in names:
            return "unresolved_in_readable_catalog"
        return "readable_named" if names[spell] else "readable_empty_name"

    def skill_status(skill):
        if not skill:
            return "zero"
        return "readable" if skill in skills else "not_in_readable_skill_catalog"

    links = Counter((skill, spell) for skill, spell, *_ in abilities.values())
    return dict(skill_rows=len(skills), ability_rows=len(abilities),
                skill_parent_links=dict(Counter(skill_status(row[0]) for row in skills.values())),
                skill_book_links=dict(Counter(name_status(row[1]) for row in skills.values())),
                ability_skill_links=dict(Counter(skill_status(row[0]) for row in abilities.values())),
                ability_name_links=dict(Counter(name_status(row[1]) for row in abilities.values())),
                ability_effect_links=dict(Counter("nonpositive" if row[1] <= 0 else
                                                   "readable_effect" if row[1] in spell_effects else
                                                   "unresolved_in_readable_catalog" for row in abilities.values())),
                unique_skill_spell_pairs=len(links), repeated_skill_spell_pairs=sum(v-1 for v in links.values()),
                class_mask_zero=sum(row[2] == 0 for row in abilities.values()),
                class_mask_distinct=len({row[2] for row in abilities.values()}),
                race_mask_both_zero=sum(row[5:] == (0, 0) for row in abilities.values()),
                race_mask_both_all_ones=sum(row[5:] == (0xFFFFFFFF, 0xFFFFFFFF) for row in abilities.values()),
                race_mask_distinct=len({row[5:] for row in abilities.values()}),
                acquire_counts=dict(Counter(row[3] for row in abilities.values())),
                rank_range=[min(row[4] for row in abilities.values()), max(row[4] for row in abilities.values())],
                unavailable_abilities=ABILITY[5], not_skill_grant_authorization=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    skills = read_skills(load(args.client, SKILL, 0))
    abilities = read_abilities(load(args.client, ABILITY))
    names = read_names(load(args.client, NAME))
    effects = read_effects(load(args.client, EFFECT))
    print(json.dumps(verify(skills, abilities, names, effects), sort_keys=True))


if __name__ == "__main__":
    main()
