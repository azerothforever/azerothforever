import unittest

from verify_local_navigation_path import parse_path

IDENTITY = (1, 39, 33, 782779, 786440)
START = (-600., -4000., 10.)
END = (-596., -3997., 10.)
HEADER = ("local_move_path=true build=71619 map=1 tile_x=39 tile_y=33 wdt=782779 root=786440 polygons=5990 "
          "start=-600,-4000,10 end=-596,-3997,10")
COMPLETE = (HEADER + " status=complete start_projection=-600,-4000,10 end_projection=-596,-3997,10 "
            "start_distance=0 end_distance=0 path_polygons=2 path_points=2 length=5\n"
            "path_xyz=-600,-4000,10\npath_xyz=-596,-3997,10\n")


class LocalPathTest(unittest.TestCase):
    def test_valid(self):
        result = parse_path(COMPLETE, IDENTITY, START, END)
        self.assertEqual(result["status"], "complete")
        self.assertEqual(result["length"], 5.)
        self.assertEqual(parse_path(HEADER+" status=projection_unavailable\n", IDENTITY, START, END),
                         {"status": "projection_unavailable"})

    def test_invalid(self):
        for bad in (COMPLETE.replace("root=786440", "root=1"), COMPLETE.replace("length=5", "length=4"),
                    COMPLETE.replace("end_distance=0", "end_distance=1"),
                    COMPLETE.replace("path_points=2", "path_points=1"),
                    COMPLETE.replace("path_xyz=-596,-3997,10", "path_xyz=-596,-3997,nan"),
                    COMPLETE.replace("path_xyz=-596,-3997,10", "path_xyz=-596,-3997,11"),
                    COMPLETE+"path_xyz=-596,-3997,10\n",
                    HEADER+" status=projection_unavailable extra=1\n"):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                parse_path(bad, IDENTITY, START, END)
