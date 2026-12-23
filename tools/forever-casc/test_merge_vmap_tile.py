#!/usr/bin/env python3
"""Small independent registry and duplicate-model bounds checks."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from merge_vmap_tile import SYNTHETIC_BASE, allocate_ids, register_model


class MergeTest(unittest.TestCase):
    def test_registry(self):
        keys = [(20, 7), (10, 7)]
        expected = {(10, 7): SYNTHETIC_BASE+1, (20, 7): SYNTHETIC_BASE+2}
        self.assertEqual(allocate_ids({SYNTHETIC_BASE}, keys), expected)
        self.assertEqual(allocate_ids({SYNTHETIC_BASE}, reversed(keys)), expected)
        with self.assertRaises(ValueError):
            allocate_ids(set(), [(10, 7), (10, 7)])

    def test_model_identity(self):
        with TemporaryDirectory() as root:
            one, two = Path(root)/"one", Path(root)/"two"
            one.write_bytes(b"model")
            two.write_bytes(b"model")
            models = {}
            register_model(models, "FILE00000001.xxx", 1, one)
            register_model(models, "FILE00000001.xxx", 1, two)
            with self.assertRaises(ValueError):
                register_model(models, "FILE00000001.xxx", 4, two)
            two.write_bytes(b"other")
            with self.assertRaises(ValueError):
                register_model(models, "FILE00000001.xxx", 1, two)


if __name__ == "__main__":
    unittest.main()
