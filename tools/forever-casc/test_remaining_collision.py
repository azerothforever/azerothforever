import subprocess
import unittest
from pathlib import Path

from test_collision_plan import PLAN, OBJECTS
from test_wmo_closure import EVIDENCE
from verify_remaining_collision import check_tile, plan_result
from verify_object_inventory import manifest_tiles


class RemainingCollisionTest(unittest.TestCase):
    def test_rejected_source_not_complete(self):
        report = plan_result(subprocess.CompletedProcess([], 1, "partial rows", "budget exceeded"), OBJECTS)
        self.assertEqual(report["status"], "source_rejected")
        self.assertEqual(report["reason"], "budget exceeded")
        self.assertFalse(report["complete_vmap"])
        with self.assertRaises(ValueError):
            plan_result(subprocess.CompletedProcess([], 1, PLAN, "failed"), OBJECTS)
        with self.assertRaises(ValueError):
            plan_result(subprocess.CompletedProcess([], 2, "", ""), OBJECTS)

    def test_complete_readonly(self):
        report = plan_result(subprocess.CompletedProcess([], 3, PLAN + EVIDENCE, ""), OBJECTS)
        self.assertEqual(report["status"], "verified_read_only")
        self.assertTrue(report["closure"]["roots"][0]["reference_closure_verified"])
        self.assertFalse(report["complete_vmap"])

    def test_unverified_identity(self):
        with self.assertRaises(ValueError):
            manifest_tiles(b"", ((0, 1, 1),))
        tile = dict(wdt_id=782779, root_adt=784305, obj0_adt=784306, obj1_adt=1)
        with self.assertRaises(ValueError):
            check_tile(Path("unused"), (1, 30, 12), tile)


if __name__ == "__main__":
    unittest.main()
