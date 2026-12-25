import unittest

from test_spell_catalog import header
from verify_skill_catalog import SKILL, ABILITY, RACE_COLUMN, read_skills, read_abilities, verify


class SkillCatalogTest(unittest.TestCase):
    def test_skills(self):
        identity = (*SKILL[:3], 2, 2, 0, 0, 0)
        text = header(identity) + "skillLineID=1 parent=0 spellBook=9\nskillLineID=2 parent=1 spellBook=0\n"
        skills = read_skills(text, identity)
        self.assertEqual(skills, {1: (0, 9), 2: (1, 0)})
        for bad in (text.replace("skillLineID=2", "skillLineID=1"),
                    text.replace("skillLineID=2", "skillLineID=4096"),
                    text.replace("parent=1", "parent=-1"),
                    text.replace("spellBook=9", "spellBook=2147483648")):
            with self.assertRaises(ValueError):
                read_skills(bad, identity)

    def test_abilities(self):
        identity = (*ABILITY[:3], 4, 3, 1, 1, 0)
        text = header(identity) + RACE_COLUMN + "\n" + (
            "skillAbilityID=42 skill=6 spell=7 classMask=128 acquire=2 rank=1 race0=4294967295 race1=4294967295\n"
            "skillAbilityID=43 skill=6 spell=7 classMask=0 acquire=0 rank=0 race0=0 race1=0\n"
            "skillAbilityID=44 skill=8 spell=9 classMask=0 acquire=0 rank=5 race0=1 race1=2\n")
        abilities = read_abilities(text, identity)
        summary = verify({6: (0, 7)}, abilities, {7: 2}, {101: (7, 0, 0, 3, 0, 0)})
        self.assertEqual(summary["ability_skill_links"], {"readable": 2, "not_in_readable_skill_catalog": 1})
        self.assertEqual(summary["ability_name_links"], {"readable_named": 2, "unresolved_in_readable_catalog": 1})
        self.assertEqual(summary["repeated_skill_spell_pairs"], 1)
        self.assertEqual(summary["race_mask_both_all_ones"], 1)
        self.assertEqual(summary["race_mask_both_zero"], 1)
        for bad in (text.replace("width=5", "width=4"),
                    text.replace("skillAbilityID=44", "skillAbilityID=65536"),
                    text.replace("skill=8", "skill=0"), text.replace("race1=2", "race1=-1"),
                    text.replace("race0=1", "race0=4294967296"),
                    text.replace("rank=5", "rank=32768"),
                    text.replace("spell=9", "spell=2147483648")):
            with self.assertRaises(ValueError):
                read_abilities(bad, identity)
