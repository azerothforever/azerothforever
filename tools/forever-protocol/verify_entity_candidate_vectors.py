"""Exercise the strictly bounded offline native entity fixture interface."""
import subprocess
import sys

EXE = sys.argv[1]
ORIGIN = (1, 1.25, -2.5, 3.75, .5, 32, 31, 123, 456, 3.75, 9, 0, 3.75, 9, 0,
          0, 1, 1.25, -2.5, 3.75, 0, 1)
ROW = "0 100 1 2.25 -3.5 4.75 1 1 1 10 20 1\n"


def run(payload, origin=ORIGIN):
    return subprocess.run([EXE, "--entities", *map(str, origin)], input=payload, text=True,
                          capture_output=True, timeout=10)


def main():
    empty = run("0\n")
    assert empty.returncode == 0 and empty.stdout == "entity_assessments=0\n"
    good = run("1\n" + ROW)
    assert good.returncode == 0 and good.stdout == "entity_assessments=1\ncandidate_match\n"
    for bad in ("", "1\n", "513\n", "0\nextra\n", "1\n" + ROW.rstrip("\n"),
                "1\n" + ROW.rstrip("\n") + " extra\n", "1\n" + "0"*512 + "\n",
                "1\n" + ROW.replace("0 100", "256 100"), "1\n" + ROW.replace("0 100 1", "0 100 2"),
                "1\n" + ROW.replace("10 20 1", "10 0 1"), "1\n" + ROW.replace("4.75", "nan"),
                "1\n" + ROW.replace("10 20 1", "10 20 256"), "2\n" + ROW + ROW):
        result = run(bad)
        assert result.returncode != 0 and not result.stdout, ("bad fixture accepted", repr(bad))
    wrong = list(ORIGIN)
    wrong[5] = 33
    assert run("1\n" + ROW, wrong).returncode != 0
    print("entity_fixture_vectors=passed")


if __name__ == "__main__":
    main()
