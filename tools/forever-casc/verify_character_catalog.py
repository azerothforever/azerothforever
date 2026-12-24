"""Independently verify the target 71619 character base catalog without exporting assets."""
import argparse
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
PROBE = ROOT / "build-forever-casc" / "Release" / "forever_casc_probe.exe"
IDENTITIES = (
    (1305311, "53F1783C", "4F44C796", 58),
    (1361031, "F5889D8C", "AFC9B0C2", 9),
    (1343386, "3067A8F8", "FEC46FB7", 56),
)


def validate_header(output, identity):
    _, table, layout, count = identity
    if f"tableHash=0x{table} layoutHash=0x{layout}" not in output:
        raise ValueError("unexpected character catalog identity")
    sizes = re.findall(r"^records_declared=(\d+) readable_records=(\d+) unavailable_records=(\d+) encrypted_sections=(\d+) copies=(\d+)\b", output, re.M)
    if sizes != [(str(count), str(count), "0", "0", "0")]:
        raise ValueError("character catalog not fully readable")


def ids(output, label, count):
    rows = re.findall(rf"^{label}=([0-9 ]+)$", output, re.M)
    if len(rows) != 1:
        raise ValueError(f"missing {label}")
    values = [int(v) for v in rows[0].split()]
    if len(values) != count or sorted(set(values)) != values or not all(0 < v <= 127 for v in values):
        raise ValueError(f"invalid {label}")
    return set(values)


def verify(race_output, class_output, base_output):
    for output, identity in zip((race_output, class_output, base_output), IDENTITIES):
        validate_header(output, identity)
    races = ids(race_output, "raceIDs", 58)
    classes = ids(class_output, "classIDs", 9)
    rows = re.findall(r"^charBaseID=(\d+) race=(\d+) class=(\d+) otherFactionRace=(-?\d+)$", base_output, re.M)
    triples = [tuple(map(int, row)) for row in rows]
    if len(triples) != 56 or len({row[0] for row in triples}) != 56 or len({row[1:3] for row in triples}) != 56:
        raise ValueError("duplicate or missing CharBaseInfo")
    if not all(row[0] > 0 and row[1] in races and row[2] in classes and -128 <= row[3] <= 127 for row in triples):
        raise ValueError("CharBaseInfo references unknown race/class or invalid signed byte")
    return races, classes, triples


def verify_creation(race_output, class_output, races, classes, combinations):
    race_pattern = r"^raceCreationID=(\d+) flags=(\d+) faction=(-?\d+) start=(-?\d+) raceBit=(-?\d+)$"
    class_pattern = r"^classCreationID=(\d+) flags=(\d+) start=(-?\d+)$"
    race_rows = [tuple(map(int, row)) for row in re.findall(race_pattern, race_output, re.M)]
    class_rows = [tuple(map(int, row)) for row in re.findall(class_pattern, class_output, re.M)]
    for rows, expected in ((race_rows, races), (class_rows, classes)):
        if len(rows) != len(expected) or {row[0] for row in rows} != expected:
            raise ValueError("creation metadata ID coverage mismatch")
        if not all(0 <= row[1] <= 0xFFFFFFFF and
                   all(-0x80000000 <= field <= 0x7FFFFFFF for field in row[2:]) for row in rows):
            raise ValueError("creation metadata outside signed field bounds")
    # Reference flags only; a surviving candidate is not creation permission.
    blocked = 0x1 | 0x200 | 0x1000000
    candidates = {rid for rid, flags, _, _, bit in race_rows if not flags & blocked and 0 <= bit < 64}
    supported = {(r, c) for _, r, c, _ in combinations if r in candidates}
    return race_rows, class_rows, supported


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    outputs = []
    for file_id, *_ in IDENTITIES:
        result = subprocess.run([str(PROBE), str(args.client), str(file_id)], cwd=ROOT,
                                capture_output=True, text=True, errors="replace", timeout=60)
        if result.returncode != 0:
            raise ValueError(f"character catalog probe failed for {file_id}: {result.stderr[:200]}")
        outputs.append(result.stdout)
    races, classes, rows = verify(*outputs)
    print(f"71619 character base verified: races={len(races)} classes={len(classes)} combinations={len(rows)}")
    print("classIDs=" + " ".join(map(str, sorted(classes))))
    print("combination raceIDs=" + " ".join(map(str, sorted({r for _, r, _, _ in rows}))))
    print("otherFactionRace values=" + " ".join(map(str, sorted({other for _, _, _, other in rows}))))
    race_rows, class_rows, candidates = verify_creation(outputs[0], outputs[1], races, classes, rows)
    print("reference-filtered candidate combinations=" + str(len(candidates)))
    print("reference-filtered candidate raceIDs=" + " ".join(map(str, sorted({r for r, _ in candidates}))))
    print("excluded combination raceIDs=" + " ".join(map(str, sorted({r for _, r, _, _ in rows} -
                                                                      {r for r, _ in candidates}))))
    print("candidate race start values=" + " ".join(map(str, sorted({start for rid, _, _, start, _ in race_rows
                                                                    if rid in {r for r, _ in candidates}}))))
    print("class start values=" + " ".join(map(str, sorted({start for _, _, start in class_rows}))))
    print("not creation authorization")


if __name__ == "__main__":
    main()
