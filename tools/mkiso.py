#!/usr/bin/env python3
"""Small dependency-free ISO9660 producer for Kiwi.

Creates a readable ISO image containing the multiboot kernel, initrd and
configuration. If grub-mkrescue is installed, tools/mkiso.sh prefers it for
BIOS bootability; this fallback is intentionally honest and does not invent
a bootloader.
"""
from __future__ import annotations
import argparse
import struct
from pathlib import Path
from datetime import datetime, timezone

SECTOR = 2048

def pad(b: bytes) -> bytes:
    return b + b"\0" * ((-len(b)) % SECTOR)

def both16(v: int) -> bytes:
    return struct.pack("<H", v) + struct.pack(">H", v)

def both32(v: int) -> bytes:
    return struct.pack("<I", v) + struct.pack(">I", v)

def d7() -> bytes:
    return bytes([26, 1, 1, 0, 0, 0, 0])

def record(name: bytes, extent: int, size: int, is_dir: bool = False) -> bytes:
    n = len(name)
    length = 33 + n + (n % 2 == 0)
    out = bytearray(length)
    out[0] = length; out[1] = 0
    struct.pack_into("<I", out, 2, extent); struct.pack_into(">I", out, 6, extent)
    struct.pack_into("<I", out, 10, size); struct.pack_into(">I", out, 14, size)
    out[18:25] = d7(); out[25] = 2 if is_dir else 0
    out[26] = 0; out[27] = 0; out[28:32] = both16(1); out[32] = n
    out[33:33+n] = name
    return bytes(out)

def ident(s: str, n: int) -> bytes:
    return s.encode("ascii", "replace").upper()[:n].ljust(n, b" ")

def vol_time() -> bytes:
    t = datetime.now(timezone.utc).strftime("%Y%m%d%H%M%S00")
    return t.encode("ascii") + b"\0"

def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--kernel", required=True)
    ap.add_argument("--initrd", required=True)
    ap.add_argument("--output", required=True)
    ap.add_argument("--name", default="Kiwi")
    args = ap.parse_args()
    kernel = Path(args.kernel).read_bytes(); initrd = Path(args.initrd).read_bytes()
    kcfg = b"# Kiwi multiboot image\nkernel /KIWI.ELF\nmodule /INITRD.IMG\nappend init=/bin/init\n"
    bootcfg = b"# Boot with a multiboot-compatible bootloader (for example GRUB)\nmenuentry Kiwi { multiboot /KIWI.ELF; module /INITRD.IMG; }\n"
    readme = b"Kiwi multiboot ISO9660 image. This dependency-free fallback contains kernel/initrd payloads; use a multiboot bootloader for booting. grub-mkrescue, when installed, creates a BIOS-bootable image instead.\n"
    payloads = [("KIWI.ELF;1", kernel), ("INITRD.IMG;1", initrd), ("KIWI.CFG;1", kcfg), ("BOOT.CFG;1", bootcfg), ("README.TXT;1", readme)]
    root_extent = 20
    next_sector = root_extent + 1
    entries: list[tuple[str, bytes, int]] = []
    placed = []
    for name, data in payloads:
        extent = next_sector
        count = max(1, (len(data) + SECTOR - 1) // SECTOR)
        placed.append((name.encode("ascii"), data, extent, len(data)))
        next_sector += count
    total_sectors = next_sector
    root = bytearray()
    root += record(b"\x00", root_extent, SECTOR, True)
    root += record(b"\x01", root_extent, SECTOR, True)
    for name, _data, extent, size in placed:
        root += record(name, extent, size, False)
    root_size = len(root); root += b"\0" * ((-len(root)) % SECTOR)
    root_rec = record(b"\x00", root_extent, root_size, True)
    path = struct.pack("<BHI", 1, 0, root_extent) + b"\x00\x00" + struct.pack(">BHI", 1, 0, root_extent) + b"\x00\x00"
    # M-path table is big endian; construct explicitly rather than relying on packing order.
    path = (struct.pack("<B",1) + struct.pack("<H",0) + struct.pack("<I",root_extent) + struct.pack("<H",1) + b"\x00" +
            struct.pack(">B",1) + struct.pack(">H",0) + struct.pack(">I",root_extent) + struct.pack(">H",1) + b"\x00")
    pvd = bytearray(SECTOR); pvd[0] = 1; pvd[1:6] = b"CD001"; pvd[6] = 1
    pvd[8:40] = ident("Kiwi",32); pvd[40:72] = ident(args.name,32); pvd[72:80] = b"\0"*8
    pvd[80:88] = both32(total_sectors); pvd[88:120] = b"\0"*32
    pvd[120:124] = both16(1); pvd[124:128] = both16(1); pvd[128:132] = both16(SECTOR); pvd[132:140] = both32(len(path))
    pvd[140:144] = struct.pack("<I",18); pvd[144:148] = b"\0"*4; pvd[148:152] = struct.pack(">I",19); pvd[152:156] = b"\0"*4
    pvd[156:156+len(root_rec)] = root_rec; pvd[190:318] = ident("KIWI",128); pvd[318:446] = ident("Kiwi",128)
    pvd[446:574] = ident("Kiwi mkiso",128); pvd[574:702] = ident("Kiwi",128); pvd[702:739] = b"\0"*37; pvd[739:776] = b"\0"*37; pvd[776:813] = b"\0"*37
    vt = vol_time(); pvd[813:830] = vt; pvd[830:847] = vt; pvd[847:864] = b"\0"*17; pvd[864:881] = b"\0"*17; pvd[881] = 1; pvd[882] = 0
    terminator = bytearray(SECTOR); terminator[0]=255; terminator[1:6]=b"CD001"; terminator[6]=1
    out = bytearray(SECTOR*16); out += pvd; out += terminator
    out += pad(path); out += pad(root); out += b"\0" * ((-len(out)) % SECTOR)
    # root occupies exactly one sector in this small image; pad to planned extent
    while len(out) < root_extent*SECTOR + SECTOR: out += b"\0"
    for _name, data, extent, _size in placed:
        assert len(out) == extent*SECTOR, (len(out), extent*SECTOR)
        out += pad(data)
    out += b"\0" * ((-len(out)) % SECTOR)
    output = Path(args.output); output.parent.mkdir(parents=True, exist_ok=True); output.write_bytes(out)

if __name__ == "__main__": main()
