import unittest

from verify_display_asset_headers import parse_headers, summarize


class DisplayAssetHeadersTest(unittest.TestCase):
    output = ("display_asset_headers=true build=71619 requested=3\n"
              "assetFileDataId=1 status=m2_md21 size=248 prefix_bytes=12 error=0\n"
              "assetFileDataId=2 status=wmo_v17_prefix size=12 prefix_bytes=12 error=0\n"
              "assetFileDataId=3 status=encrypted_unavailable size=240 prefix_bytes=0 error=6002\n")

    def test_valid_inventory(self):
        self.assertEqual(parse_headers(self.output, {1, 2, 3}),
                         {1: "m2_md21", 2: "wmo_v17_prefix", 3: "encrypted_unavailable"})

    def test_invalid_inventory(self):
        for bad in (self.output.replace("build=71619", "build=71618"),
                    self.output.replace("requested=3", "requested=2"),
                    self.output.replace("assetFileDataId=3", "assetFileDataId=2"),
                    self.output.replace("assetFileDataId=3", "assetFileDataId=4"),
                    self.output.replace("size=248", "size=247"),
                    self.output.replace("prefix_bytes=12", "prefix_bytes=13"),
                    self.output.replace("prefix_bytes=12", "prefix_bytes=4"),
                    self.output.replace("error=6002", "error=0"),
                    self.output.replace("m2_md21", "renderable"),
                    self.output.splitlines()[0]):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                parse_headers(bad, {1, 2, 3})

    def test_relationship_counts(self):
        catalogs = ({10: (100,), 11: (101,), 12: (102,)}, {100: (1,), 101: (3,), 102: (0,)},
                    {1: (2, 0, 10, 0), 2: (1, 1, 11, 0), 3: (0, 1, 99, 0)},
                    {1: (0, 10, 0), 2: (1, 11, 0)})
        headers = parse_headers(self.output, {1, 2, 3})
        stats = summarize(catalogs, headers)
        self.assertEqual(stats["shared_unique_headers"], {"m2_md21": 1})
        self.assertEqual(stats["creature_display_row_headers"],
                         {"m2_md21": 1, "encrypted_unavailable": 1, "nonpositive_file_reference": 1})
        self.assertEqual(stats["appearance_row_headers"], {"m2_md21": 1, "encrypted_unavailable": 1})
        self.assertEqual(stats["gameobject_creature_row_headers"]["display_unresolved_partial"], 1)
        with self.assertRaises(ValueError):
            summarize(catalogs, {1: "m2_md21", 2: "m2_md21"})


if __name__ == "__main__":
    unittest.main()
