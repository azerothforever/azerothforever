import unittest

from verify_entity_candidate_adapter import display, entity_row, expected, parse_results


class EntityAdapterTest(unittest.TestCase):
    def setUp(self):
        self.catalogs = ({10: (20,)}, {20: (30,)}, {11: (31, 0, 0, 0), 12: (32, 1, 10, 0)}, {})
        self.headers = {30: "m2_md21", 31: "wmo_v17_prefix", 32: "m2_md21"}
        self.npc = {1: {0: 10}, 2: {0: 10, 1: 10}}
        self.go = {1: (0, 11), 2: (0, 12)}

    def ref(self, kind, ids):
        return display(kind, (0, ids), self.npc, self.go, self.catalogs, self.headers)

    def test_display(self):
        self.assertEqual(self.ref("creature", (1, 0, 0)), (10, 30, 1, "m2_md21"))
        self.assertEqual(self.ref("creature", (1, 2, 0))[-1], "ambiguous_or_missing_template")
        self.assertEqual(self.ref("creature", (2, 0, 0))[-1], "ambiguous_or_missing_model")
        self.assertEqual(self.ref("gameobject", (1,)), (11, 31, 2, "wmo_v17_prefix"))
        self.assertEqual(self.ref("gameobject", (2,))[-1], "alternate_unresolved")
        self.headers[30] = "encrypted_unavailable"
        self.assertEqual(self.ref("creature", (1, 0, 0)), (10, 30, 3, "encrypted_unavailable"))

    def test_results(self):
        row = (100, (1, 0, 0), 1, 0, 0, 1, 1, (2., -3., 4., 0.))
        reference = self.ref("creature", row[1])
        records = [entity_row("creature", row, clear, terrain, reference)
                   for clear, terrain in ((True, "terrain_above"), (True, "terrain_crossing"),
                                          (False, "terrain_uncertain"), (True, "terrain_below"),
                                          (True, "terrain_uncertain"))]
        self.assertEqual([expected(r) for r in records],
                         ["candidate_match", "obstructed", "obstructed", "below", "unavailable"])
        self.assertEqual(parse_results("entity_assessments=5\n" + "\n".join(map(expected, records)) + "\n",
                                       records)["obstructed"], 2)
        with self.assertRaises(ValueError):
            parse_results("entity_assessments=5\nobstructed\n", records)
