import unittest

from verify_spell_catalog import NAME, EFFECT, read_names, read_effects, relationships


def header(identity):
    fid, table, layout, declared, readable, unavailable, encrypted, copies = identity
    return (f"build=71619 fileDataId={fid} bytes=20 format=WDC5\n"
            f"tableHash=0x{table} layoutHash=0x{layout}\n"
            f"records_declared={declared} readable_records={readable} unavailable_records={unavailable} "
            f"encrypted_sections={encrypted} copies={copies}\n")


class SpellCatalogTest(unittest.TestCase):
    def test_names(self):
        identity = (*NAME[:3], 3, 2, 1, 1, 1)
        text = header(identity) + ("spellNameID=1 source=1 nameBytes=2\n"
                                   "spellNameID=2 source=2 nameBytes=0\n"
                                   "spellNameID=3 source=1 nameBytes=2\n")
        self.assertEqual(read_names(text, identity), {1: 2, 2: 0, 3: 2})
        for bad in (text.replace("source=1 nameBytes=2\n", "source=9 nameBytes=2\n"),
                    text.replace("spellNameID=3", "spellNameID=1"),
                    text.replace("nameBytes=2", "nameBytes=513"),
                    text.replace("copies=1", "copies=2"),
                    text.replace("source=1 nameBytes=2", "source=1 nameBytes=-2"),
                    text.replace("spellNameID=3 source=1 nameBytes=2", "spellNameID=3 source=1 nameBytes=1")):
            with self.assertRaises(ValueError):
                read_names(bad, identity)

    def test_effects_and_relationships(self):
        identity = (*EFFECT[:3], 4, 3, 1, 1, 0)
        text = header(identity) + ("spellEffectID=100 spell=1 index=0 difficulty=0 effect=3 aura=-1 trigger=0\n"
                                   "spellEffectID=101 spell=1 index=0 difficulty=0 effect=4 aura=0 trigger=3\n"
                                   "spellEffectID=102 spell=5 index=1 difficulty=2 effect=4 aura=0 trigger=-1\n")
        effects = read_effects(text, identity)
        result = relationships({1: 2, 3: 0}, effects)
        self.assertEqual(result["effect_parent_links"], {"readable_named": 2, "unresolved_in_readable_catalog": 1})
        self.assertEqual(result["trigger_links"], {"zero": 1, "readable_empty_name": 1, "negative": 1})
        self.assertEqual(result["duplicate_parent_difficulty_index"], 1)
        for bad in (text.replace("spell=5", "spell=0"),
                    text.replace("difficulty=2", "difficulty=32768"),
                    text.replace("effect=4", "effect=-1"),
                    text.replace("trigger=-1", "trigger=2147483648"),
                    text.replace("spellEffectID=102", "spellEffectID=101"),
                    text.replace("tableHash=0xF04238A5", "tableHash=0x1")):
            with self.assertRaises(ValueError):
                read_effects(bad, identity)
