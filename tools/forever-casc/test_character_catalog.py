import unittest
from verify_character_catalog import verify, verify_creation, IDENTITIES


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

    def test_creation_candidates_only(self):
        race_rows = "".join(f"raceCreationID={i} flags={1 if i == 2 else 0} faction=7 start=1 raceBit={i-1}\n"
                            for i in range(1, 59))
        class_rows = "".join(f"classCreationID={i} flags=0 start=-1\n" for i in range(1, 10))
        races, classes, combos = verify(RACES, CLASSES, BASE)
        _, _, candidates = verify_creation(race_rows, class_rows, races, classes, combos)
        self.assertEqual(len(candidates), 55)
        self.assertNotIn((2, 1), candidates)
        for invalid in (race_rows.replace("raceCreationID=58", "raceCreationID=57"),
                        race_rows.replace("start=1", "start=2147483648")):
            with self.assertRaises(ValueError):
                verify_creation(invalid, class_rows, races, classes, combos)
        with self.assertRaises(ValueError):
            verify_creation(race_rows, class_rows.replace("classCreationID=9", "classCreationID=8"),
                            races, classes, combos)

    def test_rejections(self):
        for bad in (BASE.replace("race=56", "race=99"), BASE.replace("class=1", "class=10"),
                    BASE.replace("race=56", "race=55"), BASE.replace("otherFactionRace=-1", "otherFactionRace=128"),
                    BASE.replace("readable_records=56", "readable_records=55"), BASE.replace("FEC46FB7", "00000000")):
            with self.assertRaises(ValueError):
                verify(RACES, CLASSES, bad)


if __name__ == "__main__":
    unittest.main()
