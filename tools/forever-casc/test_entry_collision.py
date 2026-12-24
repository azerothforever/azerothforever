"""Synthetic parser checks; actual evidence is separately obtained from the native pilot."""
import unittest

from verify_entry_collision import probe_result


class EntryCollisionTest(unittest.TestCase):
    point = {"legacy_xyz": [-8949.95, -132.493, 83.5312], "actual_area": 9, "actual_height": 83.5309}
    base = ("entry_point_probed=true map=0 tile_x=32 tile_y=48 world_x=-8949.95 world_y=-132.493 "
            "saved_z=83.5312 terrain_height=83.5309 area=9 static_hit=0 static_height=none "
            "vertical_los=1 nav_found=1 nearest_world=-8949.95,-132.493,83.7812 "
            "nav_distance=0.25 nav_near_candidate=1 not_entry_authorization=true")

    def test_usable_candidate(self):
        result = probe_result(self.base, self.point)
        self.assertTrue(result["nav_near_candidate"])
        self.assertFalse(result["static_hit"])
        self.assertIsNone(result["static_height"])

    def test_second_tile_identity(self):
        second = self.base.replace("map=0", "map=1").replace("tile_y=48", "tile_y=37")
        self.assertTrue(probe_result(second, self.point, (1, 32, 37))["nav_near_candidate"])
        with self.assertRaises(ValueError):
            probe_result(second, self.point)
        with self.assertRaises(ValueError):
            probe_result(self.base, self.point, (1, 32, 37))

    def test_third_tile_identity(self):
        third = self.base.replace("tile_x=32", "tile_x=31").replace("tile_y=48", "tile_y=43")
        self.assertTrue(probe_result(third, self.point, (0, 31, 43))["nav_near_candidate"])
        with self.assertRaises(ValueError):
            probe_result(third, self.point)
        with self.assertRaises(ValueError):
            probe_result(self.base, self.point, (0, 31, 43))

    def test_rejected_result(self):
        for bad in ("", self.base + "\n" + self.base, self.base + " area=9",
                    self.base.replace("tile_x=32", "tile_x=31"),
                    self.base.replace("static_height=none", "static_height=0"),
                    self.base.replace("nav_distance=0.25", "nav_distance=1"),
                    self.base.replace("nav_found=1", "nav_found=0")):
            with self.assertRaises(ValueError):
                probe_result(bad, self.point)


if __name__ == "__main__":
    unittest.main()
