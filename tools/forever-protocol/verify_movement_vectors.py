"""Independent synthetic wire fixtures; not evidence of actual 71619 opcodes."""
import struct
import subprocess
import sys


def main():
    exe = sys.argv[1]
    guid = struct.pack("<HBB", 0x8001, 0x12, 0x78)
    pos = (1.25, -2.5, 3.75, .5)
    base = lambda flags: guid + struct.pack("<QI6fIIf", flags, 0x10203040, *pos,
                                            .25, -1., 0, 7, 1.)
    fall = struct.pack("<If", 123, -4.5)
    vectors = (
        ("--basic", base(0x80000001) + bytes(2)),
        ("--fall", base(0x80000001) + b"\x20\0" + fall + b"\0"),
        ("--direction", base(0x801) + b"\x20\0" + fall + b"\x80" +
         struct.pack("<3f", .5, .75, 2.)),
    )
    for mode, data in vectors:
        subprocess.run([exe, mode, data.hex()], check=True, timeout=30)
    actual = bytes.fromhex(subprocess.check_output([exe, "--init"], text=True, timeout=30))
    if actual != struct.pack("<i4fI", 1, *pos, 17):
        raise ValueError("world initialization vector mismatch")
    print(f"Independent Python movement vectors match ({', '.join(str(len(data)) for _, data in vectors)}, {len(actual)} bytes)")


if __name__ == "__main__":
    main()
