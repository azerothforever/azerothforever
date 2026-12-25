import unittest

from verify_start_skill_candidates import SCHEMAS, snapshot, legacy_match, raw_bit, compare


def dump(table, records):
    columns = SCHEMAS[table][0]
    schema = "\n".join(f"  `{column}` int," for column in columns)
    data = f"INSERT INTO `{table}` VALUES\n{records}\n" if records else ""
    return f"CREATE TABLE `{table}` (\n{schema}\n) ENGINE=InnoDB;\nLOCK TABLES `{table}` WRITE;\n{data}UNLOCK TABLES;\n"


class StartSkillCandidatesTest(unittest.TestCase):
    def test_snapshot(self):
        table = "playercreateinfo_skills"
        data = dump(table, "(0,1,6,0,'Mage, frost'),\n(1,0,7,1,'escaped \\' quote');")
        self.assertEqual(snapshot(table, data), [(0, 1, 6, 0), (1, 0, 7, 1)])
        for bad in (data.replace("rank", "wrong"), data.replace("6,0,", "65536,0,"),
                    data.replace("(1,0,7,1", "(0,1,6,1"), data.replace("');", "'),"),
                    data.replace("UNLOCK TABLES;", ""), data.replace("'Mage, frost'", "unquoted"),
                    dump(table, "(0,1,0,0,NULL);"), dump(table, "")):
            with self.assertRaises(ValueError):
                snapshot(table, bad)
        self.assertEqual(snapshot("playercreateinfo_spell_custom", dump("playercreateinfo_spell_custom", "")), [])

    def test_actions(self):
        table = "playercreateinfo_action"
        self.assertEqual(snapshot(table, dump(table, "(1,1,143,10,128);")), [(1, 1, 143, 10, 128)])
        for row in ("(1,1,144,10,0);", "(1,1,1,10,9);", "(1,1,1,0,0);",
                    "(0,1,1,10,0);", "(1,1,1,10,0),\n(1,1,1,11,0);"):
            with self.assertRaises(ValueError):
                snapshot(table, dump(table, row))

    def test_evidence(self):
        self.assertTrue(legacy_match(0, 90))
        self.assertFalse(legacy_match(1, 33))
        self.assertTrue(legacy_match(2, 2))
        self.assertEqual(raw_bit(0, 0, 32), "zero")
        self.assertEqual(raw_bit(0xFFFFFFFF, 0, 32), "all_ones")
        self.assertEqual(raw_bit(2, -1, 32), "unknown_bit")
        self.assertEqual(raw_bit(2, 1, 32), "bit_set")
        self.assertEqual(raw_bit(2, 0, 32), "bit_clear")
        snapshots = {
            "playercreateinfo_skills": [(1, 1, 6, 0), (0, 0, 7, 0)],
            "playercreateinfo_action": [(1, 1, 0, 10, 0), (1, 1, 1, 11, 0), (1, 1, 2, 12, 128),
                                        (2, 1, 0, 10, 0), (3, 1, 0, 10, 0)],
            "playercreateinfo_spell_custom": [],
            "playercreateinfo_cast_spell": [(0, 1, 10)],
        }
        result = compare({(1, 1), (2, 1), (4, 1)}, {1: 0, 2: 1},
                         {(1, 1), (2, 1), (3, 1)}, snapshots, {6: (0, 0)},
                         {42: (6, 10, 1, 2, 1, 1, 0)}, {10: 2, 11: 0}, {100: (10, 0, 0, 3, 0, 0)})
        self.assertEqual(result["matched_legacy_pairs"], 2)
        self.assertEqual(result["modern_pairs_without_legacy"], 1)
        self.assertEqual(result["skill_pair_rows"], {"readable_skill_id": 1, "not_in_readable_skill_catalog": 2})
        self.assertEqual(result["spell_pair_rows"]["action"], {"named_effect": 2, "empty_name_missing_effect": 1})
        self.assertEqual(result["ability_links"], {"ability_on_readable_legacy_skill": 2,
                                                  "ability_other_skill": 2, "no_readable_ability": 1})
        self.assertEqual(result["ability_mask_raw_bits"]["race"], {"bit_set": 2, "bit_clear": 2})
        self.assertEqual(result["unique_pair_spell_candidates"], 3)
        self.assertTrue(result["not_skill_grant_or_spell_cast_authorization"])
