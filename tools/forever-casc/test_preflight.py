"""Small local fixtures for the client manifest checks."""

import hashlib
from pathlib import Path
import tempfile
import unittest

from preflight import inspect_client


class PreflightTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        build = b"build-name = WOW-71619patch1.60.1_Retail\nroot = a\nencoding = b\ninstall = c\n"
        self.build_key = self.write_config(build)
        self.cdn_key = self.write_config(b"archives = test\n")
        self.write_manifest("1.60.1.71619")
        (self.root / "_forever_").mkdir()
        (self.root / "_forever_" / "Wow.exe").write_bytes(b"fixture")
        data = self.root / "Data" / "data"
        data.mkdir()
        (data / "data.000").write_bytes(b"archive")
        (data / "0000000001.idx").write_bytes(b"index")

    def write_config(self, content):
        key = hashlib.md5(content, usedforsecurity=False).hexdigest()
        path = self.root / "Data" / "config" / key[:2] / key[2:4] / key
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)
        return key

    def write_manifest(self, version):
        (self.root / ".build.info").write_text(
            "Product!STRING:0|Active!DEC:1|Version!STRING:0|Build Key!HEX:16|CDN Key!HEX:16|Branch!STRING:0\n"
            f"wowf|1|{version}|{self.build_key}|{self.cdn_key}|cn\n",
            encoding="utf-8",
        )

    def test_verified_local_snapshot(self):
        result = inspect_client(self.root)
        self.assertEqual(result["build"], 71619)
        self.assertTrue(result["config_hashes_verified"])
        self.assertFalse(result["protocol_compatibility_verified"])

    def test_rejects_different_build(self):
        self.write_manifest("1.60.1.71542")
        with self.assertRaisesRegex(ValueError, "does not match"):
            inspect_client(self.root)

    def test_rejects_tampered_config(self):
        key = self.build_key
        path = self.root / "Data" / "config" / key[:2] / key[2:4] / key
        path.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "hash mismatch"):
            inspect_client(self.root)

    def test_rejects_incomplete_storage(self):
        (self.root / "Data" / "data" / "0000000001.idx").unlink()
        with self.assertRaisesRegex(ValueError, "indexes are missing"):
            inspect_client(self.root)


if __name__ == "__main__":
    unittest.main()
