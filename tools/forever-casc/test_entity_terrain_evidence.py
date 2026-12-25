import unittest

from verify_entity_terrain_evidence import ray, square_height


def flat(r, c):
    return (0.,)*5, 1, False


class TerrainRayTest(unittest.TestCase):
    def test_flat(self):
        self.assertEqual(ray(flat, (.2,.3,2), (2.4,3.3,1)), "terrain_above")
        self.assertEqual(ray(flat, (.2,.3,-2), (2.4,3.3,-1)), "terrain_below")
        self.assertEqual(ray(flat, (.2,.3,-2), (2.4,3.3,1)), "terrain_crossing")
        self.assertEqual(ray(flat, (.2,.3,-2), (.2,.3,1)), "terrain_crossing")
        self.assertEqual(ray(flat, (.2,.3,.04), (.2,.3,1)), "terrain_uncertain")

    def test_peak_between_endpoints(self):
        def peak(r,c):
            return (0,0,0,0,4), 1, False
        self.assertEqual(square_height(peak(0,0)[0], .5, .5), 4)
        self.assertEqual(ray(peak, (.1,.5,1), (.9,.5,1)), "terrain_crossing")

    def test_unknown(self):
        def hole(r,c):
            return (0.,)*5, 1, r == 1
        def seam(r,c):
            return (2.*r,)*5, 1, False
        self.assertEqual(ray(hole, (.2,.3,1), (2.4,.3,1)), "terrain_uncertain")
        self.assertEqual(ray(seam, (.2,.3,1), (2.4,.3,1)), "terrain_uncertain")
        self.assertEqual(ray(flat, (1.,.3,1), (1.,2.2,1)), "terrain_uncertain")
        with self.assertRaises(ValueError):
            ray(flat, (-1,.3,1), (1.5,.3,1))
