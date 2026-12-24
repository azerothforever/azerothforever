"""Independent synthetic object inventory reconciliation."""
import unittest

from verify_object_inventory import parse

TILE = dict(map_id=0, tile_x=32, tile_y=48, wdt_id=775971, root_adt=778027, obj0_adt=778028, obj1_adt=778029)
EVIDENCE = """mapId=0 directory=sample wdtFileDataId=775971 tileX=32 tileY=48 rootAdt=778027 obj0Adt=778028 obj1Adt=778029
terrain_validated=true adtVersion=18 MCNK=256 heightSamples=37120
sample_height=12.0 areaId=9 terrain_hole=0
object_inventory_root=123 instances=2 groups=3 group_refs=3 unique_refs=3 lod_slots=0 num_lod=0 embedded_defs=4 doodad_sets=1 root_flags=0 mods=1 modd=1 modi=1 refs_complete=1
object_inventory_complete=1 obj0=778028 obj1=778029 m2_source=7 m2_unique=5 m2_duplicates=2 m2_models=3 wmo_source=3 wmo_unique=2 wmo_duplicates=1 wmo_roots=1 readable_roots=1 groups=3 embedded_defs=4 unsupported_placement_flags=0 nonunit_scaled=0 complete_vmap=false
"""


class InventoryTest(unittest.TestCase):
    def test_complete(self):
        result = parse(EVIDENCE, TILE)
        self.assertEqual(result["m2_unique"], 5)
        self.assertEqual(result["roots"][123]["instances"], 2)
        self.assertFalse(result["complete_vmap"])

    def test_bad(self):
        for bad in (EVIDENCE.replace("obj0Adt=778028", "obj0Adt=1"),
                    EVIDENCE.replace("m2_duplicates=2", "m2_duplicates=1"),
                    EVIDENCE.replace("instances=2", "instances=1"),
                    EVIDENCE.replace("unique_refs=3", "unique_refs=2"),
                    EVIDENCE.replace("complete_vmap=false", "complete_vmap=true"),
                    EVIDENCE + EVIDENCE.splitlines()[-2]):
            with self.assertRaises(ValueError):
                parse(bad, TILE)

    def test_incomplete_root(self):
        incomplete = EVIDENCE.replace(EVIDENCE.splitlines()[-2],
                                      "object_inventory_root_error=123 instances=2 reason=unavailable")
        incomplete = incomplete.replace("object_inventory_complete=1", "object_inventory_complete=0")
        incomplete = incomplete.replace("readable_roots=1 groups=3 embedded_defs=4",
                                        "readable_roots=0 groups=0 embedded_defs=0")
        self.assertFalse(parse(incomplete, TILE)["object_inventory_complete"])


if __name__ == "__main__":
    unittest.main()
