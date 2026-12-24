import copy
import unittest
import struct

from verify_dry_collision_tile import PARENTS, THIRD_PARENTS, THIRD_TILE, FOURTH_TILE, FOURTH_PARENTS, validate_registry
from merge_vmap_tile import allocate_ids
from verify_dry_collision_tile import FIFTH_TILE, FIFTH_PARENTS, verify_fifth_liquids, liquid_fingerprint
from verify_dry_collision_tile import SIXTH_TILE, SIXTH_PARENTS, vertical_mesh_hits
from verify_legacy_wmo_liquid import EXPECTED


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

    def test_fifth_global_set_registry(self):
        reserved = sorted(list(range(1, 543)) + list(FIFTH_PARENTS))
        keys = [(138950, i) for i in range(32)] + [(163142, i) for i in range(149)]
        ids = allocate_ids(set(reserved), keys)
        reg = {"tile": list(FIFTH_TILE), "reserved": reserved,
               "direct": [{"id": i, "model": 1000} for i in range(1, 435)],
               "embedded": [{"parent": p, "index": i, "id": ids[p, i], "model": 1001} for p, i in keys]}
        direct, embedded = validate_registry(reg, FIFTH_TILE)
        self.assertEqual((len(direct), len(embedded)), (434, 181))
        with self.assertRaises(ValueError):
            validate_registry(reg, FOURTH_TILE)

    def test_vertical_raw_projection(self):
        # Two distinct floors, plus a triangle parallel to the vertical ray.
        vertices=(0.,0.,2., 1.,0.,2., 0.,1.,2., 0.,0.,5., 1.,0.,5., 0.,1.,5.,
                   0.,0.,0., 0.,0.,1., 0.,1.,1.)
        group=(0,0,(),struct.pack("<I27f",9,*vertices),tuple(range(9)),b"",None)
        self.assertEqual(vertical_mesh_hits(group,(.25,.25,3.)),[(0,2.),(1,5.)])
        self.assertEqual(vertical_mesh_hits(group,(2.,2.,3.)),[])

    def test_sixth_shortfall_empty_set_registry(self):
        reserved=sorted(list(range(1,643))+list(SIXTH_PARENTS))
        keys=[(p,i) for p,fields in SIXTH_PARENTS.items() for i in range(fields[3])]
        ids=allocate_ids(set(reserved),keys)
        reg={"tile":list(SIXTH_TILE),"reserved":reserved,
             "direct":[{"id":i,"model":1000} for i in range(1,371)],
             "embedded":[{"parent":p,"index":i,"id":ids[p,i],"model":1001} for p,i in keys]}
        direct,embedded=validate_registry(reg,SIXTH_TILE)
        self.assertEqual((len(direct),len(embedded)),(370,104))
        self.assertFalse(any(p==140627 for p,_ in embedded))
        bad=copy.deepcopy(reg)
        bad["embedded"][0]["parent"]=140627
        with self.assertRaises(ValueError):
            validate_registry(bad,SIXTH_TILE)
        with self.assertRaises(ValueError):
            validate_registry(reg,FIFTH_TILE)

    def test_fifth_liquid_fingerprint(self):
        groups = []
        expected = {}
        hashes = {}
        for gid in range(111106, 111119):
            if gid not in EXPECTED:
                groups.append((0, 0, (), b"", (), b"", None))
                continue
            flags, x, y, wet, high = EXPECTED[gid]
            heights = (x+1)*(y+1)
            codes = [wet]+[0]*14+[x*y-wet]
            tile_flags = bytes([high]*wet+[15]*(x*y-wet))
            native = struct.pack("<2I3fI", x, y, 1., 2., 3., 13) + struct.pack(f"<{heights}f", *([4.]*heights)) + tile_flags
            info = {"type": 13, "material": 1, "dimensions": (x,y), "heights": heights, "wet_tiles": wet}
            group = (flags, 0, (), b"", (), native, info)
            groups.append(group)
            expected[gid] = {"group_flags": flags, "dimensions": f"{x}x{y}", "heights": heights,
                             "wet_tiles": wet, "codes": ",".join(map(str,codes)), "high_flags": high}
            hashes[gid] = liquid_fingerprint(group)
        verify_fifth_liquids(groups, {"groups":expected}, hashes)
        for pos in (24, -1):
            bad = list(groups)
            group = list(bad[1])
            data = bytearray(group[5])
            data[pos] ^= 1
            group[5] = bytes(data)
            bad[1] = tuple(group)
            with self.assertRaises(ValueError):
                verify_fifth_liquids(bad, {"groups":expected}, hashes)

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
