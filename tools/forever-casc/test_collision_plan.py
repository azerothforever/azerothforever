import unittest

from verify_collision_plan import parse

OBJECTS = {"m2_unique": 2, "m2_models": 1, "wmo_roots": 1, "wmo_unique": 1, "groups": 1,
           "embedded_defs": 1, "roots": {10: {"groups": 1, "embedded_defs": 1, "instances": 1}}}
PLAN = """collision_plan_group=11 root=10 skip=0 bsp=5 candidates=5 nodes=1 wide=0 mpy2=1 flags=0 flags2=0 has_liquid=0 liquid_type=0 legacy_dry=0 blocked=0
collision_plan_root=10 groups=1 retained=1 skipped=0 liquid_groups=0 blocked_groups=0 bsp=5 candidates=5 declared_defs=1 actual_defs=1 sets=1 retained_refs=1 dry_candidate=1
collision_plan_parent=12 root=10 set=0 parent_flags=8 scale=1024 selected=1 models=1 collision=0 empty=1 child_flags=0 blocked=0
collision_plan_model=123 collision=1 direct=2 embedded=0
collision_plan_model=124 collision=0 direct=0 embedded=1
collision_plan_complete=1 bytes=100 direct=2 direct_models=1 direct_collision=2 direct_empty=0 parents=1 roots=1 groups=1 retained=1 skipped=0 liquid_groups=0 blocked_groups=0 definitions=1 selected=1 selected_collision=0 selected_empty=1 model_union=2 blocked_parents=0 dry_candidate=1 complete_vmap=false
"""


class CollisionPlanTest(unittest.TestCase):
    def test_accounting(self):
        result = parse(PLAN, OBJECTS)
        self.assertEqual(result["model_union"], 2)
        self.assertEqual(result["dry_candidate"], 1)

    def test_rejections(self):
        for bad in (PLAN.replace("bytes=100", "bytes=600000000"), PLAN.replace("embedded=1", "embedded=2"),
                    PLAN.replace("child_flags=0", "child_flags=16"), PLAN.replace("has_liquid=0", "has_liquid=1"),
                    PLAN.replace("selected=1 models=1", "selected=2 models=1"),
                    PLAN + PLAN.splitlines()[0]):
            with self.assertRaises(ValueError):
                parse(bad, OBJECTS)

    def test_explicit_blocked_parent(self):
        blocked = PLAN.replace("child_flags=0 blocked=0", "child_flags=16 blocked=1").replace(
            "blocked_parents=0 dry_candidate=1", "blocked_parents=1 dry_candidate=0")
        self.assertEqual(parse(blocked, OBJECTS)["dry_candidate"], 0)


if __name__ == "__main__":
    unittest.main()
