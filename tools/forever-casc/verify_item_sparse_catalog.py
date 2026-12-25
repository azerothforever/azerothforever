"""Independently validate 71619 ItemSparse record boundaries and readable item ID coverage."""
import argparse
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    sparse = read_sparse(load(args.client, SPARSE))
    items = read_items(load(args.client, ITEM))
    print(json.dumps(compare(sparse, items), sort_keys=True))


if __name__ == "__main__":
    main()
