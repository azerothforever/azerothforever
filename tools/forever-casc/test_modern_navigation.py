import unittest
from verify_modern_navigation import parse_nav, FIFTH_TILE


class ModernNavigationTest(unittest.TestCase):
    output = ("modern_nav_entry_point_probed=true map=1 tile_x=39 tile_y=33 "
              "world_x=-618.518005 world_y=-4251.66992 saved_z=38.7179985 terrain_height=38.7179413 "
              "area=363 hole=0 liquid_layers=0 static_hit=0 static_height=none vertical_los=1 "
              "mmap_tiles=1 polygons=5990 ground=5150 water=840 nav_found=1 "
              "nearest_world=-618.518005,-4251.66992,38.916729 nav_distance=0.198730469 nav_near_candidate=1 "
              "path_found=1 path_polygons=1 path_points=2 path_end_source=-614.518005,-4248.66992,38.955986 "
              "path_end_world=-614.518005,-4248.66992,38.8326683 not_entry_authorization=true")
    expected = dict(height=38.7179413,area=363,hole=False)
    end = (-614.5180053710938,-4248.669921875,38.955986)

    def test_valid_experimental_result(self):
        r=parse_nav(self.output,self.expected,[],self.end,5990)
        self.assertEqual(r["nav_status"],"verified_local")
        self.assertEqual(r["ground"]+r["water"],r["polygons"])
        self.assertEqual(r["path_points"],2)
        self.assertTrue(r["not_entry_authorization"])

    def test_fifth_actual_experimental_result(self):
        xyz=(10311.2998046875,832.4630126953125,1326.4100341796875)
        end=(10315.2998046875,835.4630126953125,1326.38)
        expected=dict(height=1326.40686,area=188,hole=False)
        output=("modern_nav_entry_point_probed=true map=1 tile_x=30 tile_y=12 "
                "world_x=10311.2998 world_y=832.463013 saved_z=1326.41003 terrain_height=1326.40686 "
                "area=188 hole=0 liquid_layers=0 static_hit=0 static_height=none vertical_los=1 "
                "mmap_tiles=1 polygons=5671 ground=5610 water=61 nav_found=1 "
                "nearest_world=10311.2998,832.463013,1327.1377 nav_distance=0.727661133 nav_near_candidate=1 "
                "path_found=1 path_polygons=1 path_points=2 path_end_source=10315.2998,835.463013,1326.38 "
                "path_end_world=10315.2998,835.463013,1326.87793 not_entry_authorization=true")
        r=parse_nav(output,expected,[],end,5671,FIFTH_TILE,xyz)
        self.assertEqual((r["ground"],r["water"],r["path_points"]),(5610,61,2))
        for bad in (output.replace("tile_x=30","tile_x=39"),
                    output.replace("water=61","water=0"),
                    output.replace("path_found=1","path_found=0"),
                    output.replace("1326.87793","1340.0")):
            with self.assertRaises(ValueError):
                parse_nav(bad,expected,[],end,5671,FIFTH_TILE,xyz)

    def test_reject_faked_state(self):
        for bad in (self.output.replace("path_found=1","path_found=0"),
                    self.output.replace("water=840","water=0"),
                    self.output.replace("nav_distance=0.198730469","nav_distance=3.0"),
                    self.output.replace("path_end_source=-614.518005","path_end_source=-520"),
                    self.output.replace("not_entry_authorization=true","not_entry_authorization=false")):
            with self.assertRaises(ValueError):
                parse_nav(bad,self.expected,[],self.end,5990)


if __name__=="__main__":
    unittest.main()
