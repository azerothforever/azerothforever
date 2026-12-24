import unittest

from verify_display_catalog import display_rows, relationships


class DisplayCatalogTest(unittest.TestCase):
    identity = (11, "A", "B", 3, 2, 1, 1, 1)
    output = ("build=71619 fileDataId=11 bytes=100 format=WDC5\n"
              "tableHash=0xA layoutHash=0xB\n"
              "records_declared=3 readable_records=2 unavailable_records=1 encrypted_sections=1 copies=1\n"
              "row=1 source=1 model=7\nrow=2 source=2 model=0\nrow=3 source=1 model=7\n")

    def test_readable_and_copy(self):
        self.assertEqual(display_rows(self.output, self.identity, "row", ("model",)),
                         {1: (7,), 2: (0,), 3: (7,)})

    def test_bad_coverage(self):
        for bad in (self.output.replace("fileDataId=11", "fileDataId=12"),
                    self.output.replace("layoutHash=0xB", "layoutHash=0xC"),
                    self.output.replace("unavailable_records=1", "unavailable_records=0"),
                    self.output.replace("row=3", "row=1"),
                    self.output.replace("row=3 source=1", "row=3 source=5"),
                    self.output.replace("row=3 source=1 model=7", "row=3 source=1 model=8"),
                    self.output.replace("row=3 source=1 model=7", "row=3 source=3 model=7"),
                    self.output.replace("row=3 source=1 model=7", "row=3 source=1 model=7 extra=0")):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                display_rows(bad, self.identity, "row", ("model",))

    def test_relationships(self):
        stats = relationships({1: (2,), 3: (4,), 5: (0,), 6: (8,)}, {2: (100,), 8: (0,)},
                              {1: (100, 0, 0, 0), 2: (-1, 1, 9, 5), 3: (0, 1, 1, 0)},
                              {1: (0, 1, 0), 2: (1, 999, 0)})
        self.assertEqual(stats["display_links"], {"positive_model_file": 1, "model_missing_readable_catalog": 1,
                                                 "zero_model": 1, "zero_model_file": 1})
        self.assertEqual(stats["appearance_links"], {"positive_model_file": 1, "display_unresolved_partial": 1})
        self.assertEqual(stats["shared_model_file_references"], 1)
        self.assertEqual(stats["gameobject_negative_file_rows"], 1)
        self.assertEqual(stats["gameobject_creature_links"]["display_unresolved_partial"], 1)
        self.assertTrue(stats["not_visibility_authorization"])

    def test_invalid_field_bounds(self):
        for args in (({1: (65536,)}, {}, {}, {}),
                     ({}, {1: (-1,)}, {}, {}),
                     ({}, {}, {1: (1 << 31, 0, 0, 0)}, {}),
                     ({}, {}, {}, {1: (0, 1 << 31, 0)})):
            with self.subTest(args=args), self.assertRaises(ValueError):
                relationships(*args)


if __name__ == "__main__":
    unittest.main()
