import unittest
import test_modern_terrain
from verify_modern_mesh import geometry, summarize


class ModernMeshTest(unittest.TestCase):
    def test_exact_geometry(self):
        specimen=test_modern_terrain.ModernTerrainTest()
        result=geometry(specimen.fixture(),specimen.identity)
        self.assertEqual(result["hole_squares"],1021)
        self.assertEqual(result["ground"]["vertices"],37120)
        self.assertEqual(result["ground"]["triangles"],65536-4*1021)
        self.assertEqual([layer["type"] for layer in result["liquids"]],[1,2])
        self.assertEqual(sum(layer["mesh"]["triangles"] for layer in result["liquids"]),4)
        self.assertEqual(result["liquids"][0]["mesh"],result["liquids"][1]["mesh"])
        self.assertEqual(result["nav_status"],"unavailable")

    def test_reject_indices_and_winding(self):
        vertices=[(0.,0.,0.),(0.,0.,1.),(1.,0.,0.)]
        self.assertEqual(summarize(vertices,[(0,1,2)])["triangles"],1)
        for faces in ([(0,2,1)],[(0,1,3)],[(0,1,-1)]):
            with self.assertRaises(ValueError):
                summarize(vertices,faces)


if __name__=="__main__":
    unittest.main()
