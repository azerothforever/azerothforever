"""Verify the 71619 readable SpellName/SpellEffect relationship catalog without exporting names."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import subprocess

from verify_character_catalog import PROBE, ROOT

NAME = (1990283, "46C66698", "782EE721", 17845, 17218, 627, 15, 14993)
EFFECT = (1140088, "F04238A5", "5362E3D4", 44539, 43186, 1353, 15, 0)
MAX_OUTPUT = 8 * 1024 * 1024


def rows(output, identity, label, fields):
    file_id, table, layout, declared, readable, unavailable, encrypted, copies = identity
    if (len(output) > MAX_OUTPUT or declared != readable + unavailable
            or re.findall(r"^build=71619 fileDataId=(\d+) bytes=\d+ format=WDC5$", output, re.M)
            != [str(file_id)]
            or re.findall(r"^tableHash=0x([0-9A-F]+) layoutHash=0x([0-9A-F]+)$", output, re.M)
            != [(table, layout)]
            or re.findall(r"^records_declared=(\d+) readable_records=(\d+) unavailable_records=(\d+) "
                          r"encrypted_sections=(\d+) copies=(\d+)\b", output, re.M)
            != [tuple(map(str, identity[3:]))]):
        raise ValueError("unexpected spell catalog identity or coverage")
    pattern = re.compile(rf"{label}=(\d+)" + "".join(rf" {field}=(-?\d+)" for field in fields))
    result = {}
    for line in output.splitlines():
        if not line.startswith(label + "="):
            continue
        match = pattern.fullmatch(line)
        if not match:
            raise ValueError("malformed spell catalog row")
        key, *values = map(int, match.groups())
        if not 0 < key <= 0xFFFFFFFF or key in result:
            raise ValueError("invalid or duplicate spell catalog ID")
        result[key] = tuple(values)
    if len(result) != readable + copies:
        raise ValueError("spell catalog coverage differs")
    return result


def read_names(output, identity=NAME):
    names = rows(output, identity, "spellNameID", ("source", "nameBytes"))
    if sum(key != source for key, (source, _) in names.items()) != identity[7]:
        raise ValueError("SpellName copy coverage differs")
    for source, size in names.values():
        if not 0 <= size <= 512 or names.get(source) != (source, size):
            raise ValueError("SpellName copy source or string length differs")
    return {key: size for key, (_, size) in names.items()}


def read_effects(output, identity=EFFECT):
    effects = rows(output, identity, "spellEffectID", ("spell", "index", "difficulty", "effect", "aura", "trigger"))
    for parent, index, difficulty, effect, aura, trigger in effects.values():
        if (not 0 < parent <= 0xFFFFFFFF or not -(1 << 31) <= index < (1 << 31)
                or not -(1 << 15) <= difficulty < (1 << 15) or not -(1 << 15) <= aura < (1 << 15)
                or not 0 <= effect <= 0xFFFFFFFF or not -(1 << 31) <= trigger < (1 << 31)):
            raise ValueError("SpellEffect field outside verified type")
    return effects


def relationships(names, effects):
    def name_status(spell):
        if spell <= 0:
            return "zero" if not spell else "negative"
        if spell not in names:
            return "unresolved_in_readable_catalog"
        return "readable_named" if names[spell] else "readable_empty_name"

    parents = Counter(parent for parent, *_ in effects.values())
    keys = Counter((parent, difficulty, index) for parent, index, difficulty, _, _, _ in effects.values())
    trigger_links = Counter(name_status(row[-1]) for row in effects.values())
    parent_links = Counter(name_status(parent) for parent, *_ in effects.values())
    return dict(name_rows=len(names), names_with_text=sum(size > 0 for size in names.values()),
                effect_rows=len(effects), unique_effect_parents=len(parents),
                unique_parent_links=dict(Counter(name_status(parent) for parent in parents)),
                effect_parent_links=dict(parent_links), trigger_links=dict(trigger_links),
                distinct_parent_difficulty_index=len(keys), duplicate_parent_difficulty_index=sum(v-1 for v in keys.values()),
                effect_types=len({row[3] for row in effects.values()}),
                effect_index_range=[min(row[1] for row in effects.values()), max(row[1] for row in effects.values())],
                difficulty_values=sorted({row[2] for row in effects.values()}),
                unavailable_name_records=NAME[5], unavailable_effect_records=EFFECT[5],
                not_spell_cast_authorization=True)


def load(client, identity, expected_exit=3):
    result = subprocess.run([str(PROBE), str(client), str(identity[0])], cwd=ROOT,
                            capture_output=True, text=True, errors="strict", timeout=120)
    if result.returncode != expected_exit or len(result.stdout) > MAX_OUTPUT:
        raise ValueError(f"spell probe {identity[0]} failed: {result.stderr[:250]}")
    return result.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    names = read_names(load(args.client, NAME))
    effects = read_effects(load(args.client, EFFECT))
    print(json.dumps(relationships(names, effects), sort_keys=True))


if __name__ == "__main__":
    main()
