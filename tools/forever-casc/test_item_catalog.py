import unittest

from test_spell_catalog import header
from verify_item_catalog import ITEM, CLASS, ITEM_EFFECT, LINK, read_items, read_classes, read_item_effects, read_links, verify


class ItemCatalogTest(unittest.TestCase):
    def test_items(self):
        identity = (*ITEM[:3], 2, 1, 1, 1, 1)
        text = header(identity) + ("itemID=1 source=1 class=2 subclass=3 inventory=-1 icon=7\n"
                                   "itemID=2 source=1 class=2 subclass=3 inventory=-1 icon=7\n")
        self.assertEqual(read_items(text, identity), {1: (2, 3, -1, 7), 2: (2, 3, -1, 7)})
        for bad in (text.replace("itemID=2", "itemID=1"), text.replace("source=1", "source=3"),
                    text.replace("subclass=3", "subclass=256"), text.replace("inventory=-1", "inventory=-129"),
                    text.replace("source=1 class=2", "source=1 class=3", 1)):
            with self.assertRaises(ValueError):
                read_items(bad, identity)
        classes = (*CLASS[:3], 1, 1, 0, 0, 0)
        self.assertEqual(read_classes(header(classes) + "itemClassID=1 class=-1", classes), {1: (-1,)})
        with self.assertRaises(ValueError):
            read_classes(header(classes) + "itemClassID=1 class=128", classes)

    def test_effects_and_links(self):
        identity = (*ITEM_EFFECT[:3], 2, 1, 1, 1, 1)
        row = " slotRaw=1 triggerRaw=2 chargesRaw=4294967295 cooldown=-1 categoryCooldown=0 categoryRaw=65536 spell=7 specRaw=0 condition=0\n"
        text = header(identity) + "itemEffectID=1 source=1" + row + "itemEffectID=2 source=1" + row
        effects = read_item_effects(text, identity)
        for bad in (text.replace("chargesRaw=4294967295", "chargesRaw=4294967296"), text.replace("categoryRaw=65536", "categoryRaw=-1"),
                    text.replace("spell=7", "spell=2147483648"), text.replace("triggerRaw=2", "triggerRaw=-1"),
                    text.replace("condition=0", "condition=1", 1)):
            with self.assertRaises(ValueError):
                read_item_effects(bad, identity)
        link_id = (*LINK[:3], 4, 3, 1, 1, 0)
        text = header(link_id) + ("itemEffectLinkID=1 item=5 effect=1\nitemEffectLinkID=2 item=5 effect=1\n"
                                  "itemEffectLinkID=3 item=7 effect=3\n")
        links = read_links(text, link_id)
        with self.assertRaises(ValueError):
            read_links(text.replace("item=5", "item=0"), link_id)
        result = verify({5: (2, 3, -1, 1)}, {2: (2,)}, effects, links, {7: 1}, {1: (7, 0, 0, 3, 0, 0)})
        self.assertEqual(result["link_status"], {"readable_item_readable_effect": 2, "unresolved_item_unresolved_effect": 1})
        self.assertEqual(result["effect_spell_links"], {"named_effect": 2})
        self.assertEqual(result["effect_raw_outside_reference_width"]["category"], 2)
        self.assertEqual(result["duplicate_item_effect_pairs"], 1)
        self.assertTrue(result["item_sparse_not_parsed"])
