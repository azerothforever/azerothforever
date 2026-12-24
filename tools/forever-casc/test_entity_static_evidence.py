import unittest
from verify_entity_static_evidence import counts_for, parse_static

IDENTITY = (0, 28, 28, 775971, 777127)
START = (1., 2., 10., 0.)
XYZ = {(1., 2., 10.), (1., 2., 20.)}
HEADER = ("static_samples=true build=71619 map=0 tile_x=28 tile_y=28 wdt=775971 root=777127 "
          "instances=479 start=1,2,10,0 count=2\n")
A = "static_xyz=1,2,10 floor=10 ceiling=17 location=85944,712,1490,10 vertical_los=1 start_los=0\n"
B = "static_xyz=1,2,20 floor=none ceiling=none location=none vertical_los=1 start_los=1\n"


class StaticEvidence(unittest.TestCase):
    def test_same_xy_different_z(self):
        evidence = parse_static(HEADER + A + B, IDENTITY, START, XYZ)
        self.assertEqual(evidence[1., 2., 10.]["location"], (85944, 712, 1490, 10.))
        self.assertIsNone(evidence[1., 2., 20.]["floor"])
        self.assertIn("start_static_blocked", counts_for("below_surface", evidence[1., 2., 10.]))
        self.assertIn("no_static_floor_hit", counts_for("near_surface", evidence[1., 2., 20.]))

    def test_bounds_and_identity(self):
        for text in (HEADER + A, HEADER + A + A, HEADER.replace("root=777127", "root=777128") + A + B,
                     HEADER.replace("start=1,2,10,0", "start=1,2,20,0") + A + B,
                     HEADER + A.replace("floor=10", "floor=7") + B,
                     HEADER + A.replace("ceiling=17", "ceiling=nan") + B,
                     HEADER + A.replace("start_los=0", "start_los=2") + B,
                     HEADER + A + B.replace("static_xyz=1,2,20", "static_xyz=2,2,20")):
            with self.assertRaises(ValueError):
                parse_static(text, IDENTITY, START, XYZ)


if __name__ == "__main__":
    unittest.main()
