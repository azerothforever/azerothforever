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
    print("local_movement_fixture_vectors=passed")


if __name__ == "__main__":
    main()
