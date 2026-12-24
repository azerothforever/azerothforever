import unittest

from verify_local_spawn_candidates import analyze, near, rows, spawns, templates, SCHEMAS


def dump(table, body):
    cols = "\n".join(f"  `{c}` int," for c in SCHEMAS[table])
    return f"CREATE TABLE `{table}` (\n{cols}\n) ENGINE=x;\nINSERT INTO `{table}` VALUES\n{body}\n"


def creature(guid="1", x="-1", z="0", mask="0"):
    return f"({guid},1,2,0,0,0,0,{mask},7,-1,{x},-1,{z},-0.1,'ignored');"


class SpawnCandidates(unittest.TestCase):
    def test_prefix_and_bounds(self):
        source = dump("creature", creature())
        row, = spawns("creature", rows("creature", source))
        self.assertEqual(row[1], (1, 2, 0))
        self.assertEqual(row[5:7], (0, 7))
        for invalid in (source.replace("`guid`", "`bad`"), source[:-2], source.replace(");", "];"),
                        dump("creature", creature(x="nan")), dump("creature", creature(z="1e100")),
                        dump("creature", creature(mask="256")), dump("creature", creature(guid="0")),
                        dump("creature", creature()[:-1] + ",\n" + creature())):
            with self.subTest(invalid=invalid):
                # The malformed row terminator cases fail independently of the numeric checks.
                with self.assertRaises(ValueError):
                    list(spawns("creature", rows("creature", invalid)))

    def test_scope(self):
        point = dict(tile=(0, 32, 32), xyz=(-1, -1, 0))
        row, = spawns("creature", rows("creature", dump("creature", creature())))
        self.assertTrue(near(point, row))
        self.assertFalse(near(dict(point, tile=(1, 32, 32)), row))
        self.assertFalse(near(dict(point, tile=(0, 31, 32)), row))
        self.assertFalse(near(dict(point, xyz=(-1, -1, 60.01)), row))
        self.assertTrue(near(dict(point, xyz=(-1, -1, 60)), row))

    def test_templates_and_duplicates(self):
        data = [["1", "0", "10", "1", "1", "NULL"], ["1", "1", "11", "1", "0", "0"]]
        obj = [["3", "2", "12"]]
        npc, go = templates(data, obj)
        self.assertEqual(npc[1], {0: 10, 1: 11})
        self.assertEqual(go[3], (2, 12))
        for n, g in ((data + data[:1], obj), (data, obj + obj),
                     ([["1", "4", "10", "1", "1", "NULL"]], obj)):
            with self.assertRaises(ValueError):
                templates(n, g)

    def test_aggregate_preserves_alternatives_and_orientation(self):
        a = dict(tile=(0, 32, 32), xyz=(-1, -1, 0), orientation=0)
        b = dict(a, orientation=1)
        row, = spawns("creature", rows("creature", dump("creature", creature())))
        obj = (1, (3,), 0, 0, 0, 1, 0, (-1, -1, 0, 0))
        catalogs = ({10: (1,), 11: (2,)}, {1: (100,), 2: (101,)}, {12: (0, 2, 10, 13)}, {})
        headers = {100: "m2_md21", 101: "encrypted_unavailable"}
        result = analyze([a, b], [row], [obj], {1: {0: 10, 1: 11}}, {3: (2, 12)}, catalogs, headers)
        expected = {"m2_md21": 1, "encrypted_unavailable": 1, "legacy_template_unresolved": 1}
        self.assertEqual(result["unique"]["npc_models"], expected)
        self.assertEqual(result["unique"]["go_direct"], {"nonpositive_file_reference": 1})
        self.assertEqual(result["unique"]["go_creature"], {"m2_md21": 1})
        self.assertEqual(result["unique"]["entities"], {"creature": 1, "gameobject": 1})
        self.assertEqual(len(result["points"]), 2)
        self.assertEqual(result["points"][0]["summary"], result["points"][1]["summary"])


if __name__ == "__main__":
    unittest.main()
