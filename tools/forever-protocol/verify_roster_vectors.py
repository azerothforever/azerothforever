"""Independent reference roster golden vectors (synthetic only, not target client evidence)."""
import struct
import subprocess
import sys


def pack(fmt, *values):
    return struct.pack("<" + fmt, *values)


def expected_vectors():
    empty = bytes([0x80, 0]) + pack("IIiIIII", 0, 0, 60, 0, 0, 0, 0)
    header = bytes([0x8A, 0xC0]) + pack("IIiIIIII", 1, 0, 60, 1, 1, 1, 0, 0x10203040)
    char = bytes.fromhex("81811122330c")
    char += pack("IHBBBhIBiifffQ", 0x46010046, 3, 1, 1, 8, 0x1234, 2, 42, 1, 12,
                 1.25, -2.5, 3.75, 0x0102030405060708)
    char += bytes.fromhex("04804420")
    char += pack("IIIIBIII", 1, 2, 4, 8, 9, 100, 10, 7)
    char += b"".join(pack("IIBBIIiB", 1000+i, 2000+i, i, i+1, 3000+i, 4000+i, -5-i, i % 3)
                     for i in range(19))
    char += pack("iqqi5i2IiIIi", 17, 0x0102030405060708, 0x1112131415161718, 71619,
                 -1, 2, 3, 4, 5, 164, 165, -2, 321, 6, 2)
    char += pack("IIII", 51, 61, 52, 62)
    char += bytes.fromhex("102c") + "A中".encode() + b"Xu"
    char += bytes([0x40]) + pack("IIII", 0x12345678, 0, 0, 4)
    races = pack("bI", 1, 2) + pack("bI", 8, 12345) + bytes([0xA0])
    races += pack("bI", 1, 0) + bytes([0x40, 0xA2])
    return empty, header + char + races + pack("ii", 10, 2) + pack("bb", 95, 1)


def main():
    output = subprocess.run([sys.argv[1], "--vectors"], check=True, capture_output=True, text=True, timeout=30)
    actual = tuple(bytes.fromhex(line) for line in output.stdout.splitlines())
    expected = expected_vectors()
    if actual != expected:
        for i, (got, want) in enumerate(zip(actual, expected)):
            if got != want:
                mismatch = next((k for k, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
                raise ValueError(f"roster vector {i} mismatch at {mismatch}: lengths {len(got)}/{len(want)}")
        raise ValueError("wrong number of roster vectors")
    print(f"Independent Python roster vectors match ({len(expected[0])}, {len(expected[1])} bytes)")


if __name__ == "__main__":
    main()
