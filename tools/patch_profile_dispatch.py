"""Redirect the bundled scheduler's internal run-queue pop for profiling."""

import argparse
import struct
import subprocess
from pathlib import Path


def patch_dispatch(elf: Path, cross: str) -> None:
    names = {"__osDispatchThread", "__osPopThread", "profile_dispatch"}
    symbols = {}
    for line in subprocess.check_output([cross + "nm", str(elf)], text=True).splitlines():
        fields = line.split()
        if len(fields) == 3 and fields[2] in names:
            symbols[fields[2]] = int(fields[0], 16)

    if symbols.keys() != names:
        raise SystemExit("Missing profile dispatch symbols")

    call = symbols["__osDispatchThread"] + 4
    original = symbols["__osPopThread"]
    hook = symbols["profile_dispatch"]
    if any(address & 3 or (call + 4) >> 28 != address >> 28 for address in (original, hook)):
        raise SystemExit("Profile dispatch jump target is out of range")

    sections = subprocess.check_output([cross + "objdump", "-h", str(elf)], text=True)
    main = next((line.split() for line in sections.splitlines() if line.split()[1:2] == [".main"]), None)
    if main is None:
        raise SystemExit("Missing resident .main section")

    size, vram, _, offset = (int(value, 16) for value in main[2:6])
    if not vram <= call <= vram + size - 4:
        raise SystemExit("Profile dispatch call is outside resident .main")

    with elf.open("r+b") as output:
        position = offset + call - vram
        output.seek(position)
        expected = 0x0C000000 | ((original >> 2) & 0x03FFFFFF)
        if output.read(4) != struct.pack(">I", expected):
            raise SystemExit("Unexpected instruction at __osDispatchThread + 4")
        output.seek(position)
        output.write(struct.pack(">I", 0x0C000000 | ((hook >> 2) & 0x03FFFFFF)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("--cross", required=True)
    args = parser.parse_args()
    patch_dispatch(args.elf, args.cross)
