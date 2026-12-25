import unittest

from test_spell_catalog import header
from verify_item_sparse_catalog import SPARSE, read_sparse, compare, read_fields, compare_fields


class ItemSparseCatalogTest(unittest.TestCase):
    def test_catalog(self):
        identity = (*SPARSE[:3], 3, 2, 1, 1, 1)
        bounds = (100, 108, 144, 0)
        text = header(identity).rstrip("\n") + " unavailable_copies=0\n" + (
            "sparse_catalog data_start=100 catalog_offset=108 prefix_bytes=144 external_id_mismatches=0\n"
            "itemSparseID=2 source=2 offset=100 length=3\n"
            "itemSparseID=3 source=3 offset=103 length=5\n"
            "itemSparseID=8 source=2 offset=100 length=3\n")
        records = read_sparse(text, identity, bounds)
        self.assertEqual(records[8], (2, 100, 3))
        self.assertEqual(compare(records, {2: (), 7: ()})["readable_both"], 1)
        self.assertEqual(compare(records, {2: (), 7: ()})["physical_bytes"], 8)
        for bad in (text.replace("itemSparseID=3", "itemSparseID=2"),
                    text.replace("source=2 offset=100 length=3", "source=9 offset=100 length=3", 1),
                    text.replace("offset=103", "offset=102"), text.replace("offset=103", "offset=104"),
                    text.replace("length=5", "length=0"), text.replace("length=5", "length=6"),
                    text.replace("source=2 offset=100 length=3", "source=2 offset=101 length=3", 1),
                    text.replace("external_id_mismatches=0", "external_id_mismatches=1"),
                    text.replace("unavailable_copies=0", "unavailable_copies=1"),
                    text.replace("prefix_bytes=144", "prefix_bytes=145")):
            with self.assertRaises(ValueError):
                read_sparse(bad, identity, bounds)

    def test_fields(self):
        sparse = {7: (7, 100, 308), 8: (7, 100, 308)}
        values = (" source=7 strings=1,0,0,0,0 padding=0 stack=-1 maxCount=20 startQuest=10 "
                  "requiredAbility=7 race0=4294967295 race1=0 skillRank=5 skill=6 itemLevel=25 "
                  "classMask=65535 bonding=1 slots=16 requiredLevel=-1 inventory=8 quality=2\n")
        output = ("item_sparse_fields string_fields=5 numeric_bytes=302\nitemSparseFieldsID=7" + values +
                  "itemSparseFieldsID=8" + values)
        facts = read_fields(output, sparse)
        result = compare_fields(facts, {7: (0, 0, 8, 0), 8: (0, 0, 9, 0)})
        self.assertEqual(result["item_inventory_links"], {"same_inventory": 1, "inventory_differs": 1})
        self.assertEqual(result["positive_container_slots"], 2)
        self.assertEqual(result["item_level_range"], [25, 25])
        for bad in (output.replace("numeric_bytes=302", "numeric_bytes=301"),
                    output.replace("strings=1,0,0,0,0", "strings=2,0,0,0,0"),
                    output.replace("padding=0", "padding=4"), output.replace("source=7", "source=8", 1),
                    output.replace("race0=4294967295", "race0=4294967296"),
                    output.replace("quality=2", "quality=128"),
                    output.replace("itemLevel=25", "itemLevel=26", 1),
                    output.replace("itemSparseFieldsID=8", "itemSparseFieldsID=7")):
            with self.assertRaises(ValueError):
                read_fields(bad, sparse)
