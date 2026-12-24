import struct
import unittest

from verify_liquid_layers import HEADER, LAYER, verify
from verify_liquid_query import expected_layers, squares
from verify_start_liquid import world_to_cell


class LiquidTest(unittest.TestCase):
    identity = (1, 30, 12, 782779, 784305)

    def artifact(self):
        out = HEADER.pack(b"MLQ2", 1, 71619, *self.identity, 2)
        for index in range(2):
            out += LAYER.pack(5, index, index + 1, 0, 0, 0, 0, 0, 1, 1,
                              5.0, 6.0, 1, 1, 123, 456, 4)
            out += struct.pack("<4f4B", 5.0, 5.5, 6.0, 5.0, 0, 1, 2, 255)
        return out

    def test_overlap(self):
        data = verify(self.artifact(), self.identity)
        self.assertEqual((data["layers"], data["mixed_cells"], data["overlap_squares"],
                          data["heights"], data["depth_bytes"]), (2, 1, 1, 8, 8))

    def test_query_geometry(self):
        rows = squares(self.artifact(), self.identity)
        self.assertEqual(set(rows), {(5, 0, 0)})
        self.assertEqual([layer["type"] for layer in rows[5, 0, 0]], [1, 2])
        self.assertEqual(rows[5, 0, 0][0]["depth"], [0, 1, 2, 255])
        self.assertEqual(rows[5, 0, 0][0]["candidate_height"], 5.59375)

    def test_fractional_query_and_dry_square(self):
        covered = squares(self.artifact(), self.identity)
        layers = expected_layers(covered, 5, .5, .25)
        self.assertEqual([row["candidate_height"] for row in layers], [5.3125, 5.3125])
        self.assertEqual(expected_layers(covered, 5, 1, 0), [])
        self.assertEqual(expected_layers(covered, 5, 0, 0)[0]["candidate_height"], 5.0)
        for args in ((256, 0, 0), (5, 8, 0), (5, 0, -1), (5, float("nan"), 0)):
            with self.assertRaises(ValueError):
                expected_layers(covered, *args)

    def test_world_to_cell_axes(self):
        x = (32 - 12 - 18.5/128) * 533.33333
        y = (32 - 30 - 41.25/128) * 533.33333
        cell, column, row = world_to_cell(x, y, 30, 12)
        self.assertEqual(cell, 37)
        self.assertAlmostEqual(column, 1.25, places=3)
        self.assertAlmostEqual(row, 2.5, places=3)
        self.assertEqual(world_to_cell(0, 0, 32, 32), (0, 0, 0))
        for args in ((x, y, 31, 12), (x, y, 30, 13), (float("nan"), y, 30, 12),
                     (float("inf"), y, 30, 12), (x, y, -1, 12)):
            with self.assertRaises(ValueError):
                world_to_cell(*args)

    def test_wrong_identity_and_trailing(self):
        for data, identity in ((self.artifact(), (1, 30, 13, 782779, 784305)),
                               (self.artifact() + b"x", self.identity),
                               (self.artifact()[:-1], self.identity)):
            with self.assertRaises(ValueError):
                verify(data, identity)

    def test_bad_coverage_attr_and_height(self):
        for offset, replacement in ((32 + 28, b"\x02"), (32 + 37, b"\x01"),
                                    (32 + 80 + 40, b"\x00"),
                                    (32 + 60, struct.pack("<f", float("nan")))):
            data = bytearray(self.artifact())
            data[offset:offset + len(replacement)] = replacement
            with self.assertRaises(ValueError):
                verify(data, self.identity)


if __name__ == "__main__":
    unittest.main()
