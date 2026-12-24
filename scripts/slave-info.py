#!/usr/bin/env python3
"""Show what a WHDLoad slave declares about the machine it needs. Only reads.

Layout and meaning: http://www.whdload.de/docs/autodoc.html. Nothing in ChipsetRun
uses this; docs/roadmap.md (J4) says what may be concluded from it.
"""
import argparse
from pathlib import Path
import struct

# Bits 0 to 2 follow from the source and the header of State of the Art's slave,
# 1, 4, 5 and 12 from the tests in JST. The others are in the documentation's order.
FLAGS = ("Disk", "NoError", "EmulTrap", "NoDivZero", "Req68020", "ReqAGA", "NoKbd", "EmulLineA", "EmulTrapV",
         "EmulChk", "EmulPriv", "EmulLineF", "ClearMem", "Examine", "EmulDivZero", "EmulIllegal")
CONFIRMED = {0, 1, 2, 4, 5, 12}


def header(data):
    """The slave is a load file whose first hunk starts with the header."""
    if data[:4] != b"\0\0\x03\xf3":
        raise ValueError("not an AmigaOS load file")
    start = data.find(b"\x70\xff\x4e\x75WHDLOADS")
    if start < 0:
        raise ValueError("no WHDLoad header")
    return data[start:]


def describe(data):
    slave = header(data)
    version, flags, chip, install = struct.unpack_from(">HHII", slave, 12)

    def text(offset):
        pointer = struct.unpack_from(">H", slave, offset)[0]
        return slave[pointer:slave.index(0, pointer)].decode("latin-1").replace("\n", " / ") if pointer else "-"

    yield "structure version", version
    yield "flags", f"${flags:04x}: " + (", ".join(
        name + ("" if bit in CONFIRMED else " (bit not confirmed)") for bit, name in enumerate(FLAGS) if flags >> bit & 1) or "none")
    yield "68020 or better", "required" if flags & 1 << 4 else "not declared"
    yield "AGA", "REQUIRED: not available here" if flags & 1 << 5 else "not declared; it may still be used"
    yield "memory at address 0", f"${chip:x} ({chip // 1024} KiB)" + ("" if chip <= 0x100000 else ": MORE THAN THE 1 MiB available here")
    if version >= 4:
        yield "exit key", f"${slave[31]:02x}" + (" (F10)" if slave[31] == 0x59 else "")
    if version >= 8:
        memory = struct.unpack_from(">i", slave, 32)[0]
        yield "other memory", f"${abs(memory):x}" + (", optional" if memory < 0 else "")
    if version >= 10:
        yield "name", text(36)
    if version >= 16:
        size, crc = struct.unpack_from(">IH", slave, 44)
        yield "Kickstart", f"{text(42)}, {size} bytes, checksum ${crc:04x}" if size else "-"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("slave", type=Path, nargs="+")
    for path in parser.parse_args().slave:
        print(path.name)
        try:
            for name, value in describe(path.read_bytes()):
                print(f"  {name:20} {value}")
        except (ValueError, struct.error) as error:
            print(f"  {error}")
    print("Never declared by a slave: OCS or ECS, PAL or NTSC, FPU, MMU, ports, processor speed")


if __name__ == "__main__":
    main()
