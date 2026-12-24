import unittest
from verify_character_catalog import verify, IDENTITIES


def header(identity):
    _, table, layout, count = identity
    return (f"tableHash=0x{table} layoutHash=0x{layout}\n"
            f"records_declared={count} readable_records={count} unavailable_records=0 encrypted_sections=0 copies=0\n")


RACES = header(IDENTITIES[0]) + "raceIDs=" + " ".join(map(str, range(1, 59))) + "\n"
CLASSES = header(IDENTITIES[1]) + "classIDs=" + " ".join(map(str, range(1, 10))) + "\n"
BASE = header(IDENTITIES[2]) + "".join(f"charBaseID={i} race={i} class=1 otherFactionRace=-1\n" for i in range(1, 57))


class TestCharacterCatalog(unittest.TestCase):
    def test_verified(self):
        races, classes, rows = verify(RACES, CLASSES, BASE)
        self.assertEqual((len(races), len(classes), len(rows)), (58, 9, 56))

    def test_rejections(self):
        for bad in (BASE.replace("race=56", "race=99"), BASE.replace("class=1", "class=10"),
                    BASE.replace("race=56", "race=55"), BASE.replace("otherFactionRace=-1", "otherFactionRace=128"),
                    BASE.replace("readable_records=56", "readable_records=55"), BASE.replace("FEC46FB7", "00000000")):
            with self.assertRaises(ValueError):
                verify(RACES, CLASSES, bad)


if __name__ == "__main__":
    unittest.main()
