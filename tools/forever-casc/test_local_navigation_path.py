import unittest

from verify_local_navigation_path import parse_path, select_surface_points, SURFACE_COUNTS, UNDERGROUND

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

    def test_surface_cardinality(self):
        points = []
        for tile, count in [*SURFACE_COUNTS.items(), (UNDERGROUND, 1)]:
            _, x, y = tile
            pos = ((31.5-y)*533.33333, (31.5-x)*533.33333, 10.)
            for i in range(count):
                points.append(dict(tile=tile, xyz=pos, orientation=float(i),
                                   classification="candidate_local_geometry_match"))
        self.assertEqual(len(select_surface_points(points)), 7)
        with self.assertRaises(ValueError):
            select_surface_points(points[:-1])
        duplicated = points.copy()
        third = [i for i, p in enumerate(points) if p["tile"] == (0, 31, 43)]
        duplicated[third[1]] = points[third[0]]
        with self.assertRaises(ValueError):
            select_surface_points(duplicated)
        incorrect = points.copy()
        incorrect[0] = dict(points[0], xyz=(0., 0., 10.))
        with self.assertRaises(ValueError):
            select_surface_points(incorrect)
