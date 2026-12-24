import unittest
from verify_entity_surface_evidence import classify, parse_samples


def row(height=10, area=1, hole=False):
    return dict(height=height, area=area, hole=hole)


class EntitySurfaceEvidence(unittest.TestCase):
    def test_surface_classification(self):
        s = row()
        for z, expected in ((10, "near_surface"), (9, "near_surface"), (11, "near_surface"),
                            (8.9, "below_surface"), (11.1, "above_surface")):
            self.assertEqual(classify(z, s, s, s, True), expected)
        self.assertEqual(classify(10, s, row(area=2), s, True), "surface_evidence_mismatch")
        self.assertEqual(classify(10, s, row(height=10.1), s, True), "surface_evidence_mismatch")
        self.assertEqual(classify(10, s, s, row(hole=True), True), "surface_evidence_mismatch")

    def test_hole_sentinel(self):
        s = row(hole=True)
        self.assertEqual(classify(10, s, row(-100000, hole=True), s, False), "surface_hole")
        self.assertEqual(classify(10, s, row(hole=True), s, False), "surface_evidence_mismatch")
        self.assertEqual(classify(10, s, s, s, True), "surface_hole")

    def test_token_coverage(self):
        identity = (0, 32, 48, 123, 456)
        xy = {(-1., -2.)}
        header = "surface_samples=true build=71619 map=0 tile_x=32 tile_y=48 wdt=123 root=456 count=1\n"
        value = "surface_xy=-1,-2 height=10 area=1 hole=0\n"
        self.assertEqual(parse_samples(header + value, identity, xy), {(-1., -2.): row()})
        for bad in (header, header + value + value, header.replace("root=456", "root=457") + value,
                    header + value.replace("-1,-2", "-3,-2"), header + value.replace("height=10", "height=nan"),
                    header + value.replace("height=10", "height=-100000")):
            with self.assertRaises(ValueError):
                parse_samples(bad, identity, xy)


if __name__ == "__main__":
    unittest.main()
