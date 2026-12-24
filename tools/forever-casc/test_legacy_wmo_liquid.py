import unittest
from verify_legacy_wmo_liquid import parse, EXPECTED


class LegacyWmoLiquidTest(unittest.TestCase):
    def fixture(self):
        rows = []
        for group, (flags, x, y, wet, high) in EXPECTED.items():
            codes = ",".join(map(str, [wet] + [0] * 14 + [x*y-wet]))
            rows.append(f"legacy_wmo_liquid_group={group} root=111098 parent=138950 root_flags=0 "
                        f"group_flags={flags} raw=15 dimensions={x}x{y} heights={(x+1)*(y+1)} "
                        f"wet_tiles={wet} high_flags={high} codes={codes} "
                        "candidate_type=13 material=1 sound_bank=0 material_flags=1 LVF=0")
        rows.append("legacy_wmo_liquid_inventory=1 wet_groups=4 uniform_candidates=4 selected_defs=451 "
                    "source_bytes=951572 complete_vmap=false not_entry_authorization=true")
        return "\n".join(rows)

    def test_actual_evidence_shape(self):
        result = parse(self.fixture())
        self.assertEqual(result["wet_tiles"], 150)
        self.assertFalse(result["complete_vmap"])

    def test_reject_mixed_or_missing_evidence(self):
        output = self.fixture()
        for bad in (output.replace("codes=18,0,", "codes=17,1,"),
                    output.replace("candidate_type=13", "candidate_type=unresolved"),
                    output.replace("material_flags=1", "material_flags=2"),
                    output.replace("complete_vmap=false", "complete_vmap=true"),
                    output.replace("root_flags=0", "root_flags=4"),
                    "\n".join(output.splitlines()[1:]),
                    output + "\n" + output.splitlines()[0]):
            with self.assertRaises(ValueError):
                parse(bad)
