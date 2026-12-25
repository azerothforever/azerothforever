import unittest

from test_spell_catalog import header
from verify_start_item_candidates import LOADOUT, LOADOUT_ITEM, read_loadouts, read_loadout_items, read_legacy_items, compare


class StartItemCandidatesTest(unittest.TestCase):
    def test_loadouts(self):
        identity = (*LOADOUT[:3], 2, 1, 1, 1, 0)
        text = header(identity) + "loadoutID=1 class=2 purpose=9 context=0 unknown=-1 raceMaskLow=1 raceMaskHigh=0\n"
        self.assertEqual(read_loadouts(text, identity), {1: (2, 9, 0, -1, 1, 0)})
        for bad in (text.replace("class=2", "class=128"), text.replace("context=0", "context=-1"),
                    text.replace("raceMaskHigh=0", "raceMaskHigh=4294967296")):
            with self.assertRaises(ValueError):
                read_loadouts(bad, identity)
        items = (*LOADOUT_ITEM[:3], 2, 2, 0, 0, 0)
        text = header(items) + "loadoutItemID=1 loadout=1 item=2\nloadoutItemID=2 loadout=1 item=3\n"
        self.assertEqual(read_loadout_items(text, items), {1: (1, 2), 2: (1, 3)})
        for bad in (text.replace("loadout=1", "loadout=0"), text.replace("item=2", "item=0"),
                    text.replace("loadoutItemID=2", "loadoutItemID=1")):
            with self.assertRaises(ValueError):
                read_loadout_items(bad, items)

    def test_legacy(self):
        text = ("CREATE TABLE `playercreateinfo_item` (\n  `race` int,\n  `class` int,\n  `itemid` int,\n"
                "  `amount` int,\n  `Note` varchar(255)\n) ENGINE=X;\nLOCK TABLES `playercreateinfo_item` WRITE;\n"
                "INSERT INTO `playercreateinfo_item` VALUES\n(0,6,40582,-1,'removal');\nUNLOCK TABLES;\n")
        self.assertEqual(read_legacy_items(text), {(0, 6, 40582): -1})
        for bad in (text.replace("amount", "count"), text.replace("40582,-1", "40582,0"),
                    text.replace("40582,-1", "40582,-2"), text.replace("0,6,", "0,33,"),
                    text.replace("');", "'),"), text.replace("UNLOCK TABLES;", "")):
            with self.assertRaises(ValueError):
                read_legacy_items(bad)

    def test_compare(self):
        facts = {5: (5, (), 0, {"inventory": 2, "skill": 3, "requiredAbility": 7, "startQuest": 9,
                               "classMask": 1, "race0": 1, "race1": 0})}
        result = compare({(1, 1), (2, 1)}, {1: 0, 2: 1}, {1: (1, 9, 0, 0, 1, 0), 2: (1, 3, 0, 0, 0, 0)},
                         {10: (1, 5), 11: (1, 6), 12: (2, 7), 13: (3, 8)},
                         {5: (0, 0, 2, 0), 6: (0, 0, 3, 0)}, facts, {1: ()}, {2: (5, 1), 3: (5, 2)},
                         {3: ()}, {7: 1}, {1: (7, 0, 0, 3, 0, 0)}, {(0, 1, 9): -1})
        self.assertEqual(result["candidate_loadout_items"]["item_coverage"], {"readable_both": 1, "no_readable_sparse": 1})
        self.assertEqual(result["candidate_loadout_items"]["required_skill"], {"readable": 1})
        self.assertEqual(result["candidate_loadout_items"]["required_ability"], {"readable_name_and_effect": 1})
        self.assertEqual(result["loadout_links_unresolved"], 1)
        self.assertEqual(result["raw_loadout_race_bits"], {"bit_set": 1, "bit_clear": 1})
        self.assertEqual(result["raw_item_race_bits"], {"bit_set": 1, "bit_clear": 1})
        self.assertEqual(result["raw_item_class_bits"], {"bit_set": 2})
        self.assertEqual(result["legacy_custom_matching_modern_pair_rows"], 2)
        self.assertTrue(result["not_loadout_selection_or_item_grant_authorization"])
