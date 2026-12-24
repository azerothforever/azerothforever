import copy
import unittest

from verify_dry_collision_tile import PARENTS, THIRD_PARENTS, THIRD_TILE, FOURTH_TILE, FOURTH_PARENTS, validate_registry
from merge_vmap_tile import allocate_ids


def fixture():
    original = list(range(1, 331)) + sorted(PARENTS)
    original.sort()
    direct = [{"id": i, "model": 1000} for i in range(1, 283)]
    keys = [(173791, i) for i in range(103, 116)] + [(340064, i) for i in range(24, 39)]
    ids = allocate_ids(set(original), keys)
    embedded = [{"parent": p, "index": i, "id": ids[p, i], "model": 1001} for p, i in keys]
    return {"tile": [1, 32, 37], "reserved": original, "direct": direct, "embedded": embedded}


class RegistryTest(unittest.TestCase):
    def test_complete(self):
        direct, embedded = validate_registry(fixture())
        self.assertEqual((len(direct), len(embedded)), (282, 28))

    def test_third_tile_registry(self):
        reserved = sorted(list(range(1, 743)) + list(THIRD_PARENTS))
        keys = [(48527, i) for i in range(30)] + [(158740, i) for i in range(268)]
        ids = allocate_ids(set(reserved), keys)
        reg = {"tile": list(THIRD_TILE), "reserved": reserved,
               "direct": [{"id": i, "model": 1000} for i in range(1, 686)],
               "embedded": [{"parent": p, "index": i, "id": ids[p, i], "model": 1001} for p, i in keys]}
        direct, embedded = validate_registry(reg, THIRD_TILE)
        self.assertEqual((len(direct), len(embedded)), (685, 298))
        with self.assertRaises(ValueError):
            validate_registry(reg)
        with self.assertRaises(ValueError):
            validate_registry(fixture(), THIRD_TILE)
        with self.assertRaises(ValueError):
            validate_registry(reg, (0, 32, 48))

    def test_fourth_shared_root_registry(self):
        reserved = sorted(list(range(1, 575)) + list(FOURTH_PARENTS))
        keys = [(parent, i) for parent, fields in FOURTH_PARENTS.items() for i in range(fields[3])]
        ids = allocate_ids(set(reserved), keys)
        reg = {"tile": list(FOURTH_TILE), "reserved": reserved,
               "direct": [{"id": i, "model": 1000} for i in range(1, 426)],
               "embedded": [{"parent": p, "index": i, "id": ids[p, i], "model": 1001} for p, i in keys]}
        direct, embedded = validate_registry(reg, FOURTH_TILE)
        self.assertEqual((len(direct), len(embedded)), (425, 108))
        self.assertEqual(len({fields[0] for fields in FOURTH_PARENTS.values()}), 9)
        self.assertEqual([FOURTH_PARENTS[p][0] for p in (451824,451825,451835)], [107915]*3)
        for change in (lambda r: r["reserved"].remove(451825),
                       lambda r: r["direct"][0].update(id=451824),
                       lambda r: r["embedded"][0].update(parent=451835),
                       lambda r: r.update(tile=list(THIRD_TILE))):
            bad = copy.deepcopy(reg)
            change(bad)
            with self.assertRaises(ValueError):
                validate_registry(bad, FOURTH_TILE)

    def test_invalid(self):
        reg = fixture()
        for change in (lambda r: r["direct"][0].update(id=173791),
                       lambda r: r["embedded"][0].update(id=9),
                       lambda r: r["direct"][0].update(model=True),
                       lambda r: r["embedded"][0].update(model=0),
                       lambda r: r["embedded"][0].update(index=2048),
                       lambda r: r["reserved"].pop(),
                       lambda r: r["embedded"].append(r["embedded"][0])):
            bad = copy.deepcopy(reg)
            change(bad)
            with self.assertRaises(ValueError):
                validate_registry(bad)


if __name__ == "__main__":
    unittest.main()
