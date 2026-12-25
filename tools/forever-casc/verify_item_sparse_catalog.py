"""Independently validate 71619 ItemSparse record boundaries and readable item ID coverage."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re

from verify_item_catalog import ITEM, read_items
from verify_spell_catalog import load, rows

SPARSE = (1572924, "919BE54E", "6FCC3191", 19417, 19327, 90, 16, 54)
BOUNDS = (3212, 6569188, 6840198, 0)


def read_sparse(output, identity=SPARSE, bounds=BOUNDS):
    metadata = re.findall(r"^sparse_catalog data_start=(\d+) catalog_offset=(\d+) prefix_bytes=(\d+) "
                          r"external_id_mismatches=(\d+)$", output, re.M)
    unavailable = re.findall(r"^records_declared=.* unavailable_copies=(\d+)$", output, re.M)
    if metadata != [tuple(map(str, bounds))] or unavailable != ["0"]:
        raise ValueError("unexpected sparse catalog boundaries or external IDs")
    start, catalog, prefix, mismatches = bounds
    if not 0 < start < catalog < prefix or mismatches or prefix != catalog + identity[4]*14 + identity[7]*8:
        raise ValueError("sparse catalog metadata inconsistent")
    records = rows(output, identity, "itemSparseID", ("source", "offset", "length"))
    originals = []
    copies = 0
    for key, (source, offset, length) in records.items():
        if (not 0 < length <= 8192 or not start <= offset < offset + length <= catalog
                or records.get(source) != (source, offset, length)):
            raise ValueError("sparse record or copy source invalid")
        if key == source:
            originals.append((offset, length))
        else:
            copies += 1
    if len(originals) != identity[4] or copies != identity[7]:
        raise ValueError("sparse original/copy count differs")
    end = start
    for offset, count in sorted(originals):
        if offset != end:
            raise ValueError("sparse record overlap or gap")
        end += count
    if end != catalog:
        raise ValueError("sparse record data coverage differs")
    return records


FIELD_NAMES = ("stack", "maxCount", "startQuest", "requiredAbility", "race0", "race1", "skillRank",
               "skill", "itemLevel", "classMask", "bonding", "slots", "requiredLevel", "inventory", "quality")
NUMERIC_BYTES = 302


def read_fields(output, sparse):
    shape = re.findall(r"^item_sparse_fields string_fields=(\d+) numeric_bytes=(\d+)$", output, re.M)
    if shape != [("5", str(NUMERIC_BYTES))]:
        raise ValueError("unverified ItemSparse field shape")
    pattern = re.compile(r"itemSparseFieldsID=(\d+) source=(\d+) strings=(\d+),(\d+),(\d+),(\d+),(\d+)"
                         r" padding=(\d+)" + "".join(rf" {field}=(-?\d+)" for field in FIELD_NAMES))
    facts = {}
    for line in output.splitlines():
        if not line.startswith("itemSparseFieldsID="):
            continue
        match = pattern.fullmatch(line)
        if not match:
            raise ValueError("malformed ItemSparse field row")
        key, source, *values = map(int, match.groups())
        lengths, padding, numbers = tuple(values[:5]), values[5], values[6:]
        if (key not in sparse or key in facts or source != sparse[key][0] or not 0 <= padding <= 3
                or sum(lengths) + 5 + NUMERIC_BYTES + padding != sparse[key][2]):
            raise ValueError("ItemSparse field row bounds or source differs")
        record = dict(zip(FIELD_NAMES, numbers))
        for field in FIELD_NAMES:
            value = record[field]
            if field in ("stack", "maxCount", "startQuest"):
                valid = -(1 << 31) <= value < (1 << 31)
            elif field in ("requiredAbility", "race0", "race1"):
                valid = 0 <= value <= 0xFFFFFFFF
            elif field in ("skillRank", "skill", "itemLevel", "classMask"):
                valid = 0 <= value <= 65535
            elif field in ("bonding", "slots"):
                valid = 0 <= value <= 255
            else:
                valid = -128 <= value <= 127
            if not valid:
                raise ValueError("ItemSparse field outside verified width")
        facts[key] = (source, lengths, padding, record)
    if facts.keys() != sparse.keys():
        raise ValueError("ItemSparse field coverage differs")
    for row in facts.values():
        if facts.get(row[0]) != row:
            raise ValueError("ItemSparse field copy differs")
    return facts


def compare(sparse, items):
    lengths = [length for key, (source, _, length) in sparse.items() if key == source]
    if not lengths:
        raise ValueError("no readable sparse records")
    return dict(sparse_ids=len(sparse), physical_records=len(lengths),
                copy_records=len(sparse)-len(lengths),
                physical_bytes=sum(lengths), min_record_length=min(lengths), max_record_length=max(lengths),
                distinct_record_lengths=len(set(lengths)),
                item_ids=len(items), readable_both=len(sparse.keys() & items.keys()),
                sparse_only_readable=len(sparse.keys() - items.keys()),
                item_only_readable=len(items.keys() - sparse.keys()),
                unavailable_sparse_records=SPARSE[5], encrypted_sections=SPARSE[6],
                record_fields_not_interpreted=True, not_item_grant_authorization=True)


def compare_fields(facts, items):
    values = [row[3] for row in facts.values()]
    if not values:
        raise ValueError("no readable ItemSparse fields")
    return dict(fields_rows=len(facts),
                named_rows=sum(row[1][4] > 0 for row in facts.values()),
                physical_padding=dict(Counter(row[2] for key, row in facts.items() if key == row[0])),
                item_inventory_links=dict(Counter(
                    "not_in_readable_item" if key not in items else
                    "same_inventory" if row[3]["inventory"] == items[key][2] else "inventory_differs"
                    for key, row in facts.items())),
                item_level_range=[min(row["itemLevel"] for row in values), max(row["itemLevel"] for row in values)],
                required_level_range=[min(row["requiredLevel"] for row in values),
                                      max(row["requiredLevel"] for row in values)],
                stack_range=[min(row["stack"] for row in values), max(row["stack"] for row in values)],
                quality_counts=dict(Counter(row["quality"] for row in values)),
                bonding_counts=dict(Counter(row["bonding"] for row in values)),
                positive_container_slots=sum(row["slots"] > 0 for row in values),
                positive_start_quest=sum(row["startQuest"] > 0 for row in values),
                positive_required_skill=sum(row["skill"] > 0 for row in values),
                positive_required_ability=sum(row["requiredAbility"] > 0 for row in values),
                distinct_race_masks=len({(row["race0"], row["race1"]) for row in values}),
                distinct_class_masks=len({row["classMask"] for row in values}),
                race_masks_both_all_ones=sum(row["race0"] == row["race1"] == 0xFFFFFFFF for row in values),
                class_mask_32767=sum(row["classMask"] == 32767 for row in values),
                class_mask_65535=sum(row["classMask"] == 65535 for row in values),
                numeric_fields_verified_as_raw=True, not_item_equip_authorization=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    output = load(args.client, SPARSE)
    sparse = read_sparse(output)
    facts = read_fields(output, sparse)
    items = read_items(load(args.client, ITEM))
    result = compare(sparse, items)
    result.pop("record_fields_not_interpreted")
    result.update(compare_fields(facts, items))
    print(json.dumps(result, sort_keys=True))


if __name__ == "__main__":
    main()
