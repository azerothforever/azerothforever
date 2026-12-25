"""Verify measured 71619 non-sparse item catalogs without exporting client records."""
import argparse
from collections import Counter
import json
from pathlib import Path

from verify_spell_catalog import NAME, EFFECT, rows, load, read_names, read_effects

ITEM = (841626, "50238EC2", "9A2A4834", 9150, 9070, 80, 17, 22916)
CLASS = (1140189, "B977271E", "35680EB8", 17, 17, 0, 0, 0)
ITEM_EFFECT = (969941, "4002A5B1", "4CA77678", 7659, 7608, 51, 13, 5064)
LINK = (3177687, "CB674F", "96F083AD", 12716, 12664, 52, 13, 0)


def signed(value, width=32):
    return -(1 << (width - 1)) <= value < (1 << (width - 1))


def copied_rows(output, identity, label, fields):
    records = rows(output, identity, label, ("source", *fields))
    if sum(key != values[0] for key, values in records.items()) != identity[7]:
        raise ValueError("item copy coverage differs")
    for values in records.values():
        source = values[0]
        if records.get(source) != values:
            raise ValueError("item copy source or raw values differ")
    return {key: values[1:] for key, values in records.items()}


def read_items(output, identity=ITEM):
    items = copied_rows(output, identity, "itemID", ("class", "subclass", "inventory", "icon"))
    if any(not signed(cls) or not 0 <= sub <= 255 or not signed(inv, 8) or not signed(icon)
           for cls, sub, inv, icon in items.values()):
        raise ValueError("Item field outside verified types")
    return items


def read_classes(output, identity=CLASS):
    classes = rows(output, identity, "itemClassID", ("class",))
    if any(not signed(cls, 8) for cls, in classes.values()):
        raise ValueError("ItemClass ClassID outside signed byte")
    return classes


def read_item_effects(output, identity=ITEM_EFFECT):
    effects = copied_rows(output, identity, "itemEffectID",
                         ("slotRaw", "triggerRaw", "chargesRaw", "cooldown", "categoryCooldown", "categoryRaw",
                          "spell", "specRaw", "condition"))
    for slot, trigger, charges, cooldown, cat_cd, category, spell, spec, condition in effects.values():
        if (not all(0 <= value <= 0xFFFFFFFF for value in (slot, trigger, charges, category, spec))
                or not all(signed(v) for v in (cooldown, cat_cd, spell, condition))):
            raise ValueError("ItemEffect field outside verified types")
    return effects


def read_links(output, identity=LINK):
    links = rows(output, identity, "itemEffectLinkID", ("item", "effect"))
    if any(not 0 < item <= 0xFFFFFFFF or not signed(effect) for item, effect in links.values()):
        raise ValueError("ItemXItemEffect field outside verified types")
    return links


def verify(items, classes, effects, links, spell_names, spell_effects):
    class_values = {cls for cls, in classes.values()}
    spell_parents = {row[0] for row in spell_effects.values()}

    def spell_status(spell):
        if spell <= 0:
            return "zero" if not spell else "negative"
        name = "missing_name" if spell not in spell_names else "named" if spell_names[spell] else "empty_name"
        return name + ("_effect" if spell in spell_parents else "_missing_effect")

    def link_status(item, effect):
        return ("readable_item" if item in items else "unresolved_item") + "_" + (
            "readable_effect" if effect in effects else "nonpositive_effect" if effect <= 0 else "unresolved_effect")

    combinations = Counter(links.values())
    linked_items = {item for item, _ in links.values()}
    linked_effects = {effect for _, effect in links.values()}
    return dict(item_rows=len(items), item_class_rows=len(classes), distinct_class_values=len(class_values),
                item_class_links=dict(Counter("readable_class" if row[0] in class_values else "unresolved_class"
                                              for row in items.values())),
                distinct_subclasses=len({row[:2] for row in items.values()}),
                inventory_types=dict(Counter(row[2] for row in items.values())),
                positive_icon_items=sum(row[3] > 0 for row in items.values()),
                item_effect_rows=len(effects), trigger_raw_values=dict(Counter(row[1] for row in effects.values())),
                effect_raw_outside_reference_width={
                    "slot": sum(row[0] > 255 for row in effects.values()),
                    "trigger": sum(row[1] > 255 for row in effects.values()),
                    "charges": sum(65535 < row[2] < 0xFFFF8000 for row in effects.values()),
                    "category": sum(row[5] > 65535 for row in effects.values()),
                    "spec": sum(row[7] > 65535 for row in effects.values())},
                effect_spell_links=dict(Counter(spell_status(row[6]) for row in effects.values())),
                unique_effect_spell_ids=len({row[6] for row in effects.values() if row[6] > 0}),
                link_rows=len(links), unique_item_effect_pairs=len(combinations),
                duplicate_item_effect_pairs=sum(v-1 for v in combinations.values()),
                link_status=dict(Counter(link_status(item, effect) for item, effect in links.values())),
                unique_link_items=len(linked_items), readable_link_items=len(linked_items & items.keys()),
                unique_link_effects=len(linked_effects), readable_link_effects=len(linked_effects & effects.keys()),
                unavailable_item_records=ITEM[5], unavailable_effect_records=ITEM_EFFECT[5],
                unavailable_link_records=LINK[5], item_sparse_not_parsed=True, not_item_grant_authorization=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    items = read_items(load(args.client, ITEM))
    classes = read_classes(load(args.client, CLASS, 0))
    effects = read_item_effects(load(args.client, ITEM_EFFECT))
    links = read_links(load(args.client, LINK))
    names = read_names(load(args.client, NAME))
    spell_effects = read_effects(load(args.client, EFFECT))
    print(json.dumps(verify(items, classes, effects, links, names, spell_effects), sort_keys=True))


if __name__ == "__main__":
    main()
