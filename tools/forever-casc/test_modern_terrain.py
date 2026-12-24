import struct
import unittest

import test_liquid_layers
from verify_modern_terrain import CELL, HEADER, DRY_IDENTITY, parse, sample


class ModernTerrainTest(unittest.TestCase):
    identity = test_liquid_layers.LiquidTest.identity

    def fixture(self):
        liquid = test_liquid_layers.LiquidTest().artifact()
        header = HEADER.pack(b"MTR2", 1, 71619, *self.identity, 256, 36, len(liquid))
        high = CELL.pack(70000, 1, 1 << 10, *([5.] * 145))
        low = CELL.pack(12, 0, 1, *([10.] * 145))
        return header + high + low * 255 + bytes([9] * 36) + liquid

    def test_roundtrip_sample(self):
        cells, flight, liquid = parse(self.fixture(), self.identity)
        self.assertEqual(len(cells), 256)
        self.assertEqual(flight, bytes([9] * 36))
        self.assertEqual(liquid, test_liquid_layers.LiquidTest().artifact())
        self.assertEqual(sample(cells, 0, 2.25, 1.25), dict(height=5., area=70000, hole=True))
        self.assertFalse(sample(cells, 0, 3.25, 1.25)["hole"])
        self.assertTrue(sample(cells, 1, 1.75, 1.75)["hole"])
        self.assertFalse(sample(cells, 1, 2., 1.)["hole"])
        with self.assertRaises(ValueError):
            sample(cells, 256, 0., 0.)
        with self.assertRaises(ValueError):
            sample(cells, 0, float("nan"), 0.)

    def test_exact_dry_format(self):
        cell=CELL.pack(154,1,1<<10,*([138.5]*145))
        header=HEADER.pack(b"MTR2",1,71619,*DRY_IDENTITY,256,0,0)
        dry=header+cell*256
        cells,flight,liquid=parse(dry,DRY_IDENTITY)
        self.assertEqual((len(cells),flight,liquid),(256,b"",b""))
        self.assertTrue(sample(cells,0,2.25,1.25)["hole"])
        self.assertFalse(sample(cells,0,3.25,1.25)["hole"])
        wrong=HEADER.pack(b"MTR2",1,71619,*self.identity,256,0,0)+cell*256
        with self.assertRaises(ValueError):
            parse(wrong,self.identity)
        wet=HEADER.pack(b"MTR2",1,71619,*DRY_IDENTITY,256,0,1)+cell*256+b"x"
        with self.assertRaises(ValueError):
            parse(wet,DRY_IDENTITY)
        for bad in (dry[:-1],dry+b"x"):
            with self.assertRaises(ValueError):
                parse(bad,DRY_IDENTITY)
        with self.assertRaises(ValueError):
            parse(dry,(0,28,29,775971,777127))

    def test_corruption(self):
        data = self.fixture()
        for invalid in (data[:-1], data+b"x"):
            with self.assertRaises(ValueError):
                parse(invalid, self.identity)
        with self.assertRaises(ValueError):
            parse(data, (1, 30, 13, 782779, 784305))
        for offset, value in ((HEADER.size+4, 2), (HEADER.size+16, 0x7FC00000),
                              (HEADER.size+CELL.size+12, 1)):
            bad=bytearray(data)
            struct.pack_into("<I",bad,offset,value)
            with self.assertRaises(ValueError):
                parse(bad,self.identity)


if __name__ == "__main__":
    unittest.main()
