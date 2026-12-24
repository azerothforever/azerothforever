import unittest
from plan_map_batch import plan, MIB, RESERVE_BYTES, parse_tile
from test_map_inventory import VALID


class TestBatchPlan(unittest.TestCase):
    def test_single(self):
        tiles = plan(VALID.encode(), 0, 8, 16, set(), RESERVE_BYTES + 2*MIB)
        self.assertEqual([(t["map_id"], t["tile_x"], t["tile_y"], t["output_name"]) for t in tiles],
                         [(0, 32, 48, "0004832.map")])
        self.assertEqual(plan(VALID.encode(), 0, 8, 16, {(0,32,48)}, RESERVE_BYTES + 2*MIB), [])
        self.assertEqual(plan(VALID.encode(), 1, 8, 16, set(), RESERVE_BYTES + 2*MIB), [])

    def test_explicit_root_selection_and_resume(self):
        tile = parse_tile("0:32:48")
        options = (VALID.encode(), None, 4, 4)
        self.assertEqual(len(plan(*options, set(), RESERVE_BYTES + 2*MIB, {tile})), 1)
        self.assertEqual(plan(*options, {tile}, RESERVE_BYTES + 2*MIB, {tile}), [])
        with self.assertRaises(ValueError):
            plan(*options, set(), RESERVE_BYTES + 2*MIB, {(0, 0, 0)})
        with self.assertRaises(ValueError):
            plan(VALID.encode(), 1, 4, 4, set(), RESERVE_BYTES + 2*MIB, {tile})

    def test_space_and_batch_bounds(self):
        for count, budget, free in ((0, 16, RESERVE_BYTES + MIB), (33, 16, RESERVE_BYTES + MIB),
                                    (8, 100, RESERVE_BYTES + MIB), (8, 16, RESERVE_BYTES)):
            with self.assertRaises(ValueError):
                plan(VALID.encode(), None, count, budget, set(), free)


if __name__ == "__main__":
    unittest.main()
