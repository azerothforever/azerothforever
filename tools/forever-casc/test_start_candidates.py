"""Synthetic checks for strict legacy candidate parsing and terrain evidence."""
import unittest

from verify_start_candidates import candidate_points, compare_point, parse_legacy, tile_for
from run_map_batch import native_sample
from verify_world_entry_candidates import expected


class TestStartCandidates(unittest.TestCase):
    def test_legacy_and_intersection(self):
        sql = ("INSERT INTO `playercreateinfo` VALUES\n"
               "(1,1,0,12,-8949.95,-132.493,83.5312,0),\n"
               "(1,2,0,12,-8949.95,-132.493,83.5312,0),\n"
               "(1,6,609,4298,2355.84,-5664.77,426.028,3.65997);")
        rows = parse_legacy(sql)
        points, missing, old = candidate_points(rows, {(1, 1), (1, 2), (95, 1)})
        self.assertEqual(len(points), 1)
        self.assertEqual(missing, [(95, 1)])
        self.assertEqual(old, [(1, 6)])
        self.assertEqual(tile_for(rows[1, 1]), (0, 32, 48))

    def test_native_evidence(self):
        self.assertEqual(native_sample("native_map_only=true height=83.53 area=9"),
                         {"height": 83.53, "area": 9, "hole": False})
        self.assertTrue(native_sample("native_map_only=true height=-100000 area=9")["hole"])
        for bad in ("", "native_map_only=true height=nan area=9",
                    "native_map_only=true height=1 area=65536",
                    "native_map_only=true height=1 area=9\nnative_map_only=true height=1 area=9"):
            with self.assertRaises(ValueError):
                native_sample(bad)
        point = {"native_status": "native_point_verified", "actual_height": 83.53, "native_runtime_height": 83.54,
                 "actual_area": 9, "native_runtime_area": 9, "hole": False, "native_runtime_hole": False,
                 "legacy_xyz": (-8949.95, -132.493, 83.5312)}
        self.assertEqual(expected(point), "candidate_geometry_match")
        self.assertEqual(expected(dict(point, legacy_xyz=(0, 0, 85))), "height_mismatch")
        self.assertEqual(expected(dict(point, native_runtime_hole=True)), "evidence_mismatch")
        self.assertEqual(expected(dict(point, native_status="unavailable")), "evidence_unavailable")

    def test_invalid_legacy(self):
        prefix = "INSERT INTO `playercreateinfo` VALUES "
        for row in ("(1,1,0,12,NaN,0,0,0);", "(1,1,0,12,0,0,0,-1);",
                    "(1,1,0,12,0,0,0,0),(1,1,0,12,1,0,0,0);",
                    "(1,1,0,12,0,0,0,0,1);"):
            with self.assertRaises(ValueError):
                parse_legacy(prefix + row)
        with self.assertRaises(ValueError):
            tile_for((0, 1, 999999, 0, 0, 0))

    def test_sample_identity_and_holes(self):
        tile = {"map_id": 0, "tile_x": 32, "tile_y": 48, "wdt_id": 123, "root_adt": 456}
        text = ("mapId=0 tileX=32 tileY=48 wdtFileDataId=123 rootAdt=456\n"
                "terrain_validated=true MCNK=256 heightSamples=37120\n"
                "sample_height=83.53 areaId=9 terrain_hole=0\n")
        point = (0, 12, -8949.95, -132.493, 83.5312, 0)
        result = compare_point(point, tile, text)
        self.assertTrue(result["near_terrain_candidate"])
        self.assertEqual(result["actual_area"], 9)
        self.assertFalse(compare_point(point, tile, text.replace("terrain_hole=0", "terrain_hole=1"))[
            "near_terrain_candidate"])
        with self.assertRaises(ValueError):
            compare_point(point, tile, text.replace("rootAdt=456", "rootAdt=789"))


if __name__ == "__main__":
    unittest.main()
