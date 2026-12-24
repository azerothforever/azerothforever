import unittest
from verify_modern_entry_collision import parse_result, XYZ


class ModernEntryCollisionTest(unittest.TestCase):
    output = ("modern_entry_point_probed=true map=1 tile_x=39 tile_y=33 "
              "world_x=-618.518005 world_y=-4251.66992 saved_z=38.7179985 terrain_height=38.7179413 "
              "area=363 hole=0 liquid_layers=0 static_hit=0 static_height=none vertical_los=1 "
              "nav_status=unavailable not_entry_authorization=true")
    expected = dict(height=38.7179413, area=363, hole=False)

    def test_partial_geometry(self):
        result = parse_result(self.output, XYZ, self.expected, [])
        self.assertEqual(result["nav_status"], "unavailable")
        self.assertFalse(result["static_hit"])
        self.assertTrue(result["vertical_los"])
        self.assertTrue(result["not_entry_authorization"])

    def test_strict_identity_and_state(self):
        for bad in (self.output.replace("nav_status=unavailable","nav_status=ready"),
                    self.output.replace("tile_x=39","tile_x=38"),
                    self.output.replace("not_entry_authorization=true","not_entry_authorization=false"),
                    self.output.replace("static_height=none","static_height=1"),
                    self.output.replace("terrain_height=38.7179413","terrain_height=nan"),
                    self.output+" area=363"):
            with self.assertRaises(ValueError):
                parse_result(bad,XYZ,self.expected,[])


if __name__ == "__main__":
    unittest.main()
