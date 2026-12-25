import unittest

from verify_modern_creature_source import compare, legacy_names, read_creature, unquote


class CreatureSourceTest(unittest.TestCase):
    def test_names(self):
        self.assertEqual(unquote(r"'A\'B, C'"), "A'B, C")
        self.assertEqual(unquote("'A''B'"), "A'B")
        with self.assertRaises(ValueError):
            unquote(r"'Bad\q'")
        sql = ("CREATE TABLE `creature_template` (\n" +
               "".join(f"  `{x}` int,\n" for x in (
                   "entry", "difficulty_entry_1", "difficulty_entry_2", "difficulty_entry_3",
                   "KillCredit1", "KillCredit2", "name")) +
               ") ENGINE=...\nINSERT INTO `creature_template` VALUES\n"
               "(1,0,0,0,0,0,'A,B',0);\n")
        self.assertEqual(legacy_names(sql), ({1: "A,B"}, 1))
        with self.assertRaises(ValueError):
            legacy_names(sql.replace(");", "),"))
        locale = ("CREATE TABLE `creature_template_locale` (\n"
                  "  `entry` int,\n  `locale` char(4),\n  `Name` text,\n) ENGINE=...\n"
                  "INSERT INTO `creature_template_locale` VALUES\n"
                  "(1,'zhCN','中文',NULL,0),\n(1,'deDE',NULL,NULL,0);\n")
        self.assertEqual(legacy_names(locale, True), ({1: "中文"}, 2))

    def test_creature_rows(self):
        prefix = ("build=71619 fileDataId=841631 bytes=11158 format=WDC5\n"
                  "tableHash=0xC9D6B6B3 layoutHash=0x6E14C900\n"
                  "records_declared=190 readable_records=179 unavailable_records=11 encrypted_sections=7 copies=1\n")
        lines = [f"creatureID={i} source={i} nameHex=41 display0=10 display1=0 display2=0 display3=0"
                 for i in range(1, 180)]
        lines.append("creatureID=180 source=179 nameHex=41 display0=10 display1=0 display2=0 display3=0")
        output = prefix + "\n".join(lines)
        self.assertEqual(read_creature(output)[180], ("A", (10, 0, 0, 0)))
        with self.assertRaises(ValueError):
            read_creature(output.replace("creatureID=180 source=179", "creatureID=180 source=999"))
        with self.assertRaises(ValueError):
            read_creature(output.replace("display0=10", "display0=2147483648"))

    def test_comparison(self):
        catalogs = ({10: (20,)}, {20: (30,)}, {}, {})
        result = compare({1, 2, 3}, {1: "A"}, {2: "中文"},
                         {1: ("A", (10, 0, 0, 0)), 2: ("中文", (10, 11, 0, 0))},
                         {1: {0: 10}, 2: {0: 11}}, catalogs, {30: "m2_md21"})
        self.assertEqual(result["candidate_status"], {"exact_legacy_name": 1, "equal_display_sets": 1,
                         "exact_zhCN_name": 1, "overlap_display_sets": 1, "not_in_readable_creature": 1})
        self.assertTrue(result["not_authoritative_cross_version_mapping"])
