import json
from pathlib import Path
import struct
import tempfile
import unittest

from plan_map_batch import plan, RESERVE_BYTES, MIB
from run_map_batch import check_sample, digest, publish, recover, source_sample, write_record
from test_map_inventory import VALID

CONTENT = VALID.encode()
TILE = plan(CONTENT, 0, 1, 1, set(), RESERVE_BYTES + MIB)[0]
EVIDENCE = """mapId=0 directory=sample wdtFileDataId=775971 tileX=32 tileY=48 rootAdt=778027
terrain_validated=true adtVersion=18 MCNK=256 heightSamples=37120
sample_height=12.0 areaId=9 terrain_hole=0
"""
SAMPLE = {"height": 12.0, "area": 9, "hole": False}


def fixture():
    area = struct.pack("<4sHH256H", b"AREA", 0, 0, *([9] * 256))
    height = struct.pack("<4sIff33025f", b"MHGT", 0, 12, 12, *([12] * 33025))
    return struct.pack("<4s10I", b"MAPS", 9, 71619, 44, len(area), 44 + len(area),
                       len(height), 0, 0, 0, 0) + area + height


class TestBatchRunner(unittest.TestCase):
    def test_evidence_and_mismatch(self):
        self.assertEqual(source_sample(EVIDENCE, TILE), SAMPLE)
        for bad in (EVIDENCE.replace("778027", "1"), EVIDENCE.replace("MCNK=256", "MCNK=255"),
                    EVIDENCE.replace("12.0", "nan"), EVIDENCE + EVIDENCE):
            with self.assertRaises(ValueError):
                source_sample(bad, TILE)
        check_sample({"sample_height": 12, "sample_area": 9, "sample_hole": False}, SAMPLE)
        with self.assertRaises(ValueError):
            check_sample({"sample_height": 12, "sample_area": 8, "sample_hole": False}, SAMPLE)

    def test_recovery_and_no_overwrite(self):
        with tempfile.TemporaryDirectory() as td:
            folder = Path(td)
            artifact = folder / TILE["output_name"]
            pending = folder / "pending.map"
            data = fixture()
            pending.write_bytes(data)
            publish(pending, artifact)
            pending.write_bytes(b"do not overwrite")
            with self.assertRaises(FileExistsError):
                publish(pending, artifact)
            self.assertEqual(artifact.read_bytes(), data)
            pending.unlink()
            with self.assertRaises(ValueError):
                recover(folder, CONTENT, digest(CONTENT))
            record = {"build": 71619, "manifest_sha256": digest(CONTENT), "tile": TILE,
                      "status": "verified", "source_sample": SAMPLE, "bytes": len(data), "sha256": digest(data)}
            write_record(folder / (artifact.name + ".json"), record)
            self.assertEqual(recover(folder, CONTENT, digest(CONTENT)), {(0, 32, 48)})
            artifact.write_bytes(data[:-1] + b"\x01")
            with self.assertRaises(ValueError):
                recover(folder, CONTENT, digest(CONTENT))


if __name__ == "__main__":
    unittest.main()
