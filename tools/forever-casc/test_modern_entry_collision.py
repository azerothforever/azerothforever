import math
import struct
import unittest
from pathlib import Path
from unittest.mock import patch
from verify_modern_entry_collision import parse_result, XYZ, FIFTH_TILE, fifth_wmo_results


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

    def test_fifth_exact_candidate(self):
        xyz=(10311.2998046875,832.4630126953125,1326.4100341796875)
        output=("modern_entry_point_probed=true map=1 tile_x=30 tile_y=12 "
                "world_x=10311.2998 world_y=832.463013 saved_z=1326.41003 terrain_height=1326.40686 "
                "area=188 hole=0 liquid_layers=0 static_hit=0 static_height=none vertical_los=1 "
                "nav_status=unavailable not_entry_authorization=true")
        expected=dict(height=1326.40686,area=188,hole=False)
        self.assertEqual(parse_result(output,xyz,expected,[],FIFTH_TILE)["tile"],FIFTH_TILE)
        with self.assertRaises(ValueError):
            parse_result(output,xyz,expected,[])

    def test_fifth_wmo_wet_dry_and_transform(self):
        groups=[(0,0,(),b"",(),b"",None)]*13
        rows=[]
        for index in (1,2,3,6):
            # Synthetic flat-height, two-square grid: first dry, second wet.
            native=struct.pack("<2I3fI6f2B",2,1,0.,0.,0.,13,*([2.]*6),15,0)
            groups[index]=(0,1606+index,(),b"",(),native,{"heights":6})
            lx,ly=1.5*533.333/128,.5*533.333/128
            angle=math.radians(65)
            wx=32*533.33333-(10+math.cos(angle)*lx-math.sin(angle)*ly)
            wy=32*533.33333-(20+math.sin(angle)*lx+math.cos(angle)*ly)
            rows.append(f"fifth_wmo_liquid_group={111106+index} parent=138950 group_id={1606+index} "
                        f"type=13 wet_index=1 dry_index=0 local_height=2 world_x={wx} world_y={wy} "
                        "world_height=32 dry_rejected=1")
        placements={138950:((4,1,138950,10.,20.,30.,0.,65.,0.,1.),"FILE0001B1FA.xxx",None)}
        with patch("verify_modern_entry_collision.read_raw", return_value=(FIFTH_TILE,placements,{})), \
             patch("verify_modern_entry_collision.raw_model", return_value=(1,groups)):
            output="\n".join(rows)
            self.assertEqual(len(fifth_wmo_results(output,Path("."))),4)
            for bad in (output.replace("dry_rejected=1","dry_rejected=0"),
                        output.replace("local_height=2","local_height=3"),
                        output.replace("world_height=32","world_height=31"),
                        "\n".join(rows[:-1])):
                with self.assertRaises(ValueError):
                    fifth_wmo_results(bad,Path("."))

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
