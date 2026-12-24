import unittest
from verify_map_inventory import verify

HEADER = "# target_build=71619 map_layout=D43AFAC3 declared=2 unavailable=1\n"
COLS = "kind\tmap_id\twdt_id\tx\ty\troot_adt\tobj0_adt\tobj1_adt\ttex0_adt\tstatus\n"
MAP = "map\t0\t775971\t\t\t\t\t\t\twdt_metadata\n"
TILE = "tile\t0\t775971\t32\t48\t778027\t778028\t778029\t778030\troot_reference\n"
FOOT = "# complete=1 map_rows=1 tile_rows=1 root_rows=1 encrypted_unavailable=1\n"
VALID = HEADER + COLS + MAP + TILE + FOOT


class TestMapInventory(unittest.TestCase):
    def test_valid(self):
        self.assertEqual(verify(VALID.encode()), (1, 1, 1, 1))

    def test_rejects_partial_duplicate_wrong_root_and_wrong_wdt(self):
        for bad in (VALID.removesuffix(FOOT), VALID.replace(TILE, TILE + TILE),
                    VALID.replace("778027", "0"), VALID.replace("tile\t0\t775971", "tile\t0\t123"),
                    VALID.replace("71619", "71542"), VALID.replace("declared=2", "declared=1")):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                verify(bad.encode())


if __name__ == "__main__":
    unittest.main()
