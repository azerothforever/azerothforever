"""Synthetic bounded movement-fixture acceptance and malformed-input rejection."""
import subprocess
import sys

EXE = sys.argv[1]
ORIGIN = (1, 1.25, -2.5, 3.75, .5, 32, 31, 123, 456, 3.75, 9, 0, 3.75, 9, 0,
          0, 1, 1.25, -2.5, 3.75, 0, 1)
VALUES = (4.25, -6.5, 3.75, .5, 3.75, 9, 0, 3.75, 9, 0, 3.75, 9, 0, 3.75, 9, 0,
          1.25, -2.5, 3.75, 0, 1, 4.25, -6.5, 3.75, 0, 1, 1, 1, 1, 1, 2, 5)
ROW = " ".join(map(str, VALUES)) + "\n"
EXPECTED = ("move_fixture=true advanced=1 rejections=3 replay_rejected=1 "
            "saved_scope_unchanged=1 old_entities_invalidated=1 stationary=1\n")


def run(payload, origin=ORIGIN):
    return subprocess.run([EXE, "--move-fixture", *map(str, origin)], input=payload,
                          text=True, capture_output=True, timeout=10)


def underground():
    x, y, z = 1676.7099609375, 1678.31005859375, 121.66999816894531
    target = (x-4, y+3, 120.719)
    start = (85944, 712, 1490, 121.67, 128.306)
    end = (85944, 712, 1490, 120.719, 132.039)
    origin = (0, x, y, z, .5, 28, 28, 775971, 777127, 140, 154, 0, 140, 154, 0,
              1, 1, x, y, 121.67, 0, 1, *start, *start)
    values = (*target, .5, *(140, 154, 0)*4, x, y, z, 0, 1, *target, 0, 1, 1, 2, 1, 3, 2, 5.1)
    support = (*start, *start, *end, *end, 1, 1)
    row = " ".join(map(str, values)) + "\n"
    extra = " ".join(map(str, support)) + "\n"

    def check(data):
        return subprocess.run([EXE, "--underground-move-fixture", *map(str, origin)],
                              input=data, text=True, capture_output=True, timeout=10)

    actual = check(row+extra)
    assert actual.returncode == 0 and actual.stdout == EXPECTED.replace("rejections=3", "rejections=6"), actual.stderr
    for bad in (row, row+extra.rstrip("\n"), row+extra+"0\n", row+extra.rstrip("\n")+" 0\n",
                row+"0"*512+"\n"):
        r = check(bad)
        assert r.returncode != 0 and not r.stdout, "bad underground framing accepted"
    for i, value in ((0, 0), (2, 1491), (3, "nan"), (8, 150), (12, 1491), (19, 140), (20, 0), (21, 2)):
        bad = list(support)
        bad[i] = value
        r = check(row+" ".join(map(str, bad))+"\n")
        assert r.returncode != 0 and not r.stdout, ("bad underground support accepted", i)


def main():
    good = run(ROW)
    assert good.returncode == 0 and good.stdout == EXPECTED, good.stderr
    for bad in ("", ROW.rstrip("\n"), ROW+"0\n", ROW.rstrip("\n")+" 0\n", "0"*512+"\n"):
        r = run(bad)
        assert r.returncode != 0 and not r.stdout, "bad framing accepted"
    for i, value in ((0, "nan"), (0, "7.25"), (6, 2), (6, 1), (10, 100.), (26, 255),
                     (27, 4), (28, 0), (29, 257), (30, 1), (31, 4), (31, "nan")):
        bad = list(VALUES)
        bad[i] = value
        r = run(" ".join(map(str, bad))+"\n")
        assert r.returncode != 0 and not r.stdout, ("bad input accepted", i, value)
    wrong = list(ORIGIN)
    wrong[5] = 33
    assert run(ROW, wrong).returncode != 0
    underground()
    print("local_movement_fixture_vectors=passed")


if __name__ == "__main__":
    main()
