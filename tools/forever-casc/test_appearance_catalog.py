import unittest
from verify_appearance_catalog import verify_references, read_rows


class TestAppearanceCatalog(unittest.TestCase):
    def test_links_and_unresolved(self):
        stats = verify_references({1, 2}, {1: (1, 10, 0, 0), 2: (2, 10, 1, 0), 3: (3, 11, 0, 0)},
                                  {10: (0, 5, 0)}, {1: (10, 0, 7), 2: (0, 0, 0), 3: (99, 0, 0)},
                                  {1: (1, 0, 2), 2: (99, 4, 0)})
        self.assertEqual(stats["race_model_links"], 2)
        self.assertEqual(stats["race_model_unresolved"], 1)
        self.assertEqual(stats["race_model_sex_differences"], 1)
        self.assertEqual(stats["option_model_links"], 1)
        self.assertEqual(stats["option_no_model"], 1)
        self.assertEqual(stats["option_unresolved_positive_model"], 1)
        self.assertEqual(stats["choice_option_links"], 1)
        self.assertEqual(stats["choice_unresolved"], 1)
        self.assertEqual(stats["choice_nonzero_visibility"], 1)
        self.assertTrue(stats["not_appearance_authorization"])

    def test_duplicate_and_bounds(self):
        head = ("tableHash=0xAAAA layoutHash=0xBBBB\n"
                "records_declared=2 readable_records=2 unavailable_records=0 encrypted_sections=0 copies=0\n")
        identity = (1, "AAAA", "BBBB", 2)
        self.assertEqual(read_rows(head + "id=1 value=2\nid=2 value=3\n", identity,
                                   r"^id=(\d+) value=(\d+)$"), {1: (2,), 2: (3,)})
        with self.assertRaises(ValueError):
            read_rows(head + "id=1 value=2\nid=1 value=3\n", identity, r"^id=(\d+) value=(\d+)$")
        with self.assertRaises(ValueError):
            verify_references({1}, {1: (1, 2, 128, 0)}, {}, {}, {})


if __name__ == "__main__":
    unittest.main()
