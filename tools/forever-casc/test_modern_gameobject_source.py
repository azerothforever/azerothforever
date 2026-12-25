import unittest

from verify_modern_gameobject_source import parse_row, read_objects, spatial


ROW = ("gameObjectID=80 owner=1 display=20 nameHex=41 posBits=1065353216,3221225472,1077936128 "
       "rotBits=0,0,0,1065353216 flags=0 scaleBits=1065353216 type=5 phaseUse=0 phase=0 phaseGroup=0")


class GameObjectSourceTest(unittest.TestCase):
    def test_parser(self):
        ident, obj = parse_row(ROW)
        self.assertEqual(ident, 80)
        self.assertEqual(obj["pos"], (1., -2., 3.))
        self.assertEqual(obj["rot"], (0., 0., 0., 1.))
        self.assertEqual(obj["scale"], 1.)
        self.assertEqual(obj["name"], "A")
        with self.assertRaises(ValueError):
            parse_row(ROW.replace("1065353216,3221225472", "2143289344,3221225472"))
        with self.assertRaises(ValueError):
            read_objects(ROW + "\n" + ROW)
        with self.assertRaises(ValueError):
            parse_row(ROW.replace("display=20", "display=2147483648"))

    def test_spatial_scope(self):
        _, obj = parse_row(ROW)
        modern = {80: obj, 81: dict(obj, pos=(1.1, -2., 3.), display=21),
                  82: dict(obj, owner=0), 83: dict(obj, pos=(100., -2., 3.))}
        point = dict(tile=(1, 32, 31), xyz=(1., -2., 3.))
        legacy = {("gameobject", 5): ("gameobject", (5, (1,), 1, 0, 0, 1, 1, (1., -2., 3., 0.)))}
        result = spatial([point], modern, legacy, {1: (0, 20)}, {(1, 32, 31): {}},
                         {20: (30, 0, 0, 0), 21: (31, 0, 0, 0)},
                         {30: "m2_md21", 31: "wmo_v17_prefix"})
        self.assertEqual(result["start_pairs"], 2)
        self.assertEqual(result["local_tile_records"], 3)
        self.assertEqual(result["near_legacy_pairs"], {"exact_xyz": 1, "same_raw_display": 1,
                                                      "near_xyz": 1, "different_raw_display": 1})
        self.assertEqual(result["legacy_ambiguous"], 1)
        self.assertEqual(result["matched_distances_m"], [0., .1])
        self.assertEqual(result["matched_near_start"], 2)
