import unittest
import test_underground_entry_collision as fixture
from verify_underground_navigation import parse_navigation


class UndergroundNavigationTest(unittest.TestCase):
    actual=("underground_mtr2_surface=138.553391 area=154 hole=0 liquid_layers=0\n"
            +fixture.UndergroundEntryTest.output+"\n"
            "underground_target_probed=true world_x=1672.70996 world_y=1681.31006 floor=120.718849 "
            "ceiling=132.038925 parent=85944 root_id=712 group_id=1490 vertical_los=1\n"
            "underground_nav_probed=true map=0 tile_x=28 tile_y=28 mmap_tiles=1 polygons=4938 ground=4938 water=0 "
            "start_found=1 target_found=1 near_floor=1 start_world=1676.70996,1678.31006,121.694336 "
            "target_world=1672.70996,1681.31006,120.879311 start_distance=0.0239181519 "
            "target_distance=0.160461426 path_found=1 path_polygons=3 path_points=2 not_entry_authorization=true")
    raw_target=[(1721,120.718853),(2450,132.038927),(2803,120.718853)]

    def test_actual_underground_path(self):
        r=parse_navigation(self.actual,fixture.UndergroundEntryTest.raw,self.raw_target,4938,138.5533905)
        self.assertEqual((r["ground"],r["water"],r["path_polygons"],r["path_points"]),(4938,0,3,2))
        self.assertTrue(r["not_entry_authorization"])

    def test_reject_wrong_elevation_and_partial_route(self):
        for bad in (self.actual.replace("121.694336","138.553391"),
                    self.actual.replace("120.879311","132.038925"),
                    self.actual.replace("floor=120.718849","floor=138.553391"),
                    self.actual.replace("path_found=1","path_found=0"),
                    self.actual.replace("water=0","water=1"),
                    self.actual.replace("near_floor=1","near_floor=0"),
                    self.actual.replace("group_id=1490","group_id=1489")):
            with self.assertRaises(ValueError):
                parse_navigation(bad,fixture.UndergroundEntryTest.raw,self.raw_target,4938,138.5533905)
