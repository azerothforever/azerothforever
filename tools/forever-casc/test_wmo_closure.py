import unittest

from test_collision_plan import PLAN, OBJECTS
from verify_wmo_closure import closure, indices

EVIDENCE = """collision_closure_set=10 index=0 start=0 count=1
collision_closure_group=11 root=10 skip=0 raw_count=2 indices=0
collision_closure_parent=12 root=10 set=0 indices=0
"""


class ClosureTest(unittest.TestCase):
    def test_normal_and_shortfall(self):
        self.assertTrue(closure(PLAN + EVIDENCE, OBJECTS)["roots"][0]["reference_closure_verified"])
        short = PLAN.replace("declared_defs=1", "declared_defs=2").replace(
            "definitions=1", "definitions=2").replace("retained_refs=1 dry_candidate=1", "retained_refs=1 dry_candidate=0").replace(
            "child_flags=0 blocked=0", "child_flags=0 blocked=1").replace("blocked_parents=0 dry_candidate=1", "blocked_parents=1 dry_candidate=0")
        objects = dict(OBJECTS, embedded_defs=2, roots={10: dict(OBJECTS["roots"][10], embedded_defs=2)})
        result = closure(short + EVIDENCE, objects)
        self.assertTrue(result["roots"][0]["reference_closure_verified"])
        self.assertEqual(result["roots"][0]["missing_declared"], 1)
        self.assertEqual(result["blocked_parents"], 1)
        self.assertFalse(result["dry_candidate"])

    def test_rejections(self):
        for bad in (EVIDENCE.replace("indices=0", "indices=0,0", 1),
                    EVIDENCE.replace("indices=0", "indices=1", 1),
                    EVIDENCE.replace("count=1", "count=2"),
                    EVIDENCE.replace("skip=0", "skip=1"),
                    EVIDENCE.replace("parent=12", "parent=13"),
                    EVIDENCE.replace("raw_count=2", "raw_count=0"),
                    EVIDENCE.replace("set=0 indices=0", "set=0 indices=none"),
                    EVIDENCE.splitlines()[0] + "\n",
                    EVIDENCE + EVIDENCE.splitlines()[0] + "\n"):
            with self.assertRaises(ValueError):
                closure(PLAN + bad, OBJECTS)

    def test_overlapping_sets_and_gap(self):
        plan = PLAN.replace("sets=1", "sets=2").replace("root=10 set=0", "root=10 set=1")
        evidence = EVIDENCE.replace("root=10 set=0", "root=10 set=1")
        evidence += "collision_closure_set=10 index=1 start=0 count=1\n"
        self.assertTrue(closure(plan + evidence, OBJECTS)["roots"][0]["reference_closure_verified"])
        gap_plan = PLAN.replace("declared_defs=1 actual_defs=1", "declared_defs=2 actual_defs=2").replace(
            "definitions=1", "definitions=2")
        objects = dict(OBJECTS, embedded_defs=2, roots={10: dict(OBJECTS["roots"][10], embedded_defs=2)})
        self.assertFalse(closure(gap_plan + EVIDENCE, objects)["roots"][0]["reference_closure_verified"])
        self.assertEqual(indices("none", 0), set())


if __name__ == "__main__":
    unittest.main()
