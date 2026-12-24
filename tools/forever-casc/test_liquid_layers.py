import struct
import unittest

from verify_liquid_layers import HEADER, LAYER, verify
from verify_liquid_query import squares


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
