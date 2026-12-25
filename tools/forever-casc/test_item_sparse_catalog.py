import unittest

from test_spell_catalog import header
from verify_item_sparse_catalog import SPARSE, read_sparse, compare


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
