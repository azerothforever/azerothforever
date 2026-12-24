import unittest
from verify_creation_dependencies import verify_dependencies, rows_with_coverage


class TestDependencies(unittest.TestCase):
    def test_missing_references_preserved(self):
        result = verify_dependencies({1}, {1: None}, {3: None}, {1: (10, 0, 1), 2: (0, 0, 5)},
                                     {1: (1, 1, 7)}, {10: (1, 9, 0, 0, 1, 0), 11: (3, 9, 0, 0, 0, 0)},
                                     {1: (10, 100), 2: (11, 101), 3: (12, 102)})
        self.assertEqual(result["option_condition_missing_ids"], [5])
        self.assertEqual(result["choice_visibility_missing_ids"], [7])
        self.assertEqual(result["reference_new_character_loadout_candidates"], 1)
        self.assertEqual(result["new_character_unknown_class_ids"], [3])
        self.assertEqual(result["items_linked_to_readable_loadout"], 2)
        self.assertEqual(result["items_linked_to_candidate_new_loadout"], 1)
        self.assertEqual(result["unresolved_loadout_ids"], [12])

    def test_partial_and_copy_accounting(self):
        header = ("tableHash=0xA layoutHash=0xB\n"
                  "records_declared=2 readable_records=1 unavailable_records=1 encrypted_sections=1 copies=1\n")
        identity = (1, "A", "B", 2)
        data = header + "id=4 value=3\nid=5 value=3\n"
        self.assertEqual(rows_with_coverage(data, identity, r"^id=(\d+) value=(\d+)$", 1, 1),
                         {4: (3,), 5: (3,)})
        with self.assertRaises(ValueError):
            rows_with_coverage(data, identity, r"^id=(\d+) value=(\d+)$")
        with self.assertRaises(ValueError):
            rows_with_coverage(data.replace("id=5", "id=4"), identity, r"^id=(\d+) value=(\d+)$", 1, 1)


if __name__ == "__main__":
    unittest.main()
