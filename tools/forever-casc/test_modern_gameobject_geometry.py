import unittest

from verify_modern_gameobject_geometry import matched, ray_classes


class GameObjectGeometryTest(unittest.TestCase):
    def test_unique(self):
        modern = {1: dict(owner=1, display=20, pos=(1., -2., 3.)),
                  2: dict(owner=1, display=21, pos=(5., -2., 3.))}
        old = {("gameobject", 8): ("gameobject", (8, (1,), 1, 0, 0, 1, 1, (1.1, -2., 3., 0.))),
               ("gameobject", 9): ("gameobject", (9, (2,), 1, 0, 0, 1, 1, (5.1, -2., 3., 0.)))}
        templates = {1: (0, 20), 2: (0, 21)}
        self.assertEqual(set(matched(modern, old, templates)), {1, 2})
        with self.assertRaises(ValueError):
            matched(modern, old, {1: (0, 21), 2: (0, 21)})
        modern[3] = dict(modern[1])
        with self.assertRaises(ValueError):
            matched(modern, old, templates)

    def test_ray_class_comparison(self):
        def flat(r, c):
            return (0.,)*5, 1, False
        identity = (1, 32, 31, 123, 456)
        start = (1., -2., 3., 0.)
        clear = dict(floor=None, ceiling=None, location=None, start_los=True, vertical_los=True)
        a = ray_classes(flat, identity, start, (2., -3., 3.), "above_surface", clear)
        b = ray_classes(flat, identity, start, (2.002, -3., 3.), "above_surface", clear)
        self.assertEqual(a, b)
        self.assertIn("terrain_above", a)
        blocked = dict(clear, start_los=False)
        self.assertNotEqual(a, ray_classes(flat, identity, start, (2., -3., 3.), "above_surface", blocked))
        self.assertNotEqual(a, ray_classes(flat, identity, start, (2., -3., -7.), "below_surface", clear))
