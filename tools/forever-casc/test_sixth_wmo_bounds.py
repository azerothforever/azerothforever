import unittest
from verify_sixth_wmo_bounds import inside, local_point, parse_bounds, vec, internal, XYZ, PARENTS


class SixthWmoBoundsTest(unittest.TestCase):
    def test_coordinate_inverse(self):
        # Rotated model at non-zero origin: Rz(90) maps local x to world y.
        for point,rotation,want in (((10,22,30),(0,90,0),(1,0,0)),
                                    ((10,20,28),(90,0,0),(1,0,0)),
                                    ((10,20,32),(0,0,90),(0,1,0))):
            actual=local_point(point,(10,20,30),rotation,2)
            for a,v in zip(actual,want):
                self.assertAlmostEqual(a,v)
        self.assertTrue(inside((0,0,0),(-1,-1,-1),(1,1,1)))
        self.assertFalse(inside((0,0,-2),(-1,-1,-1),(1,1,1)))
        self.assertAlmostEqual(internal(XYZ)[2],XYZ[2])
        with self.assertRaises(ValueError):
            inside((0,0,0),(1,0,0),(-1,1,1))
        with self.assertRaises(ValueError):
            vec("0,nan,0")

    def fixture(self):
        groups=[5,2,2,12,6]
        rows=[]
        for (parent,root),count in zip(PARENTS.items(),groups):
            rows.append(f"sixth_wmo_parent={parent} root={root} root_id=1 root_flags=5 group_count={count} "
                        "declared_defs=1 set=0 flags=12 scale=1024 position=0,0,0 rotation=0,0,0 "
                        "lower=-1,-1,-1 upper=1,1,1")
            for gid in range(root+1,root+count+1):
                rows.append(f"sixth_wmo_group={gid} root={root} parent={parent} group_id=1 flags=9 flags2=0 "
                            "skipped=0 has_liquid=0 vertices=3 bsp=1 lower=-1,-1,-1 upper=1,1,1")
        rows.append("sixth_wmo_bounds_inventory=1 parents=5 groups=27 source_bytes=10 "
                    "complete_vmap=false not_entry_authorization=true")
        return "\n".join(rows)

    def test_complete_and_reject_wrong_evidence(self):
        output=self.fixture()
        parents,groups,size=parse_bounds(output)
        self.assertEqual((len(parents),len(groups),size),(5,27,10))
        for bad in (output.replace("scale=1024","scale=0"),
                    output.replace("lower=-1,-1,-1","lower=2,2,2"),
                    output.replace("has_liquid=0","has_liquid=1"),
                    output.replace("not_entry_authorization=true","not_entry_authorization=false"),
                    output+"\n"+output.splitlines()[0],
                    "\n".join(output.splitlines()[1:])):
            with self.assertRaises(ValueError):
                parse_bounds(bad)
