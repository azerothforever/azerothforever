import unittest
from verify_underground_entry_collision import parse_result


class UndergroundEntryTest(unittest.TestCase):
    output=("underground_entry_point_probed=true map=0 tile_x=28 tile_y=28 world_x=1676.70996 "
            "world_y=1678.31006 saved_z=121.669998 instances=479 parent=85944 root_id=712 group_id=1490 "
            "floor=121.670418 down_hit=121.670418 ceiling=128.306152 location_ground=121.670418 "
            "group_floor=121.670418 group_ceiling=128.306152 headroom=6.63573456 vertical_los=1 "
            "nav_status=unavailable not_entry_authorization=true")
    raw=dict(source_group=110655,logical_group=1490,
             heights=[(1694,121.670416348),(2431,128.306157695),(2879,121.670416348)])

    def test_actual_floor_and_ceiling(self):
        r=parse_result(self.output,self.raw)
        self.assertAlmostEqual(r["headroom"],6.63573456)
        self.assertEqual(r["group_id"],1490)
        self.assertTrue(r["not_entry_authorization"])

    def test_reject_surface_or_wrong_group(self):
        for bad in (self.output.replace("floor=121.670418","floor=138.553"),
                    self.output.replace("group_id=1490","group_id=1489"),
                    self.output.replace("ceiling=128.306152","ceiling=nan"),
                    self.output.replace("vertical_los=1","vertical_los=0"),
                    self.output.replace("headroom=6.63573456","headroom=1"),
                    self.output.replace("nav_status=unavailable","nav_status=verified_local"),
                    self.output.replace("not_entry_authorization=true","not_entry_authorization=false")):
            with self.assertRaises(ValueError):
                parse_result(bad,self.raw)
