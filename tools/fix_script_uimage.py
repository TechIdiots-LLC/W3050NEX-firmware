#!/usr/bin/env python3
"""Recompute the legacy-uImage CRCs for the "main update script" after its bytes
were edited (e.g. spapp2 chunk md5 literals changed by repack.sh).

The device's bootstrap does `source` on this uImage; U-Boot verifies BOTH the
64-byte header CRC and the data CRC32 before executing it. Editing any payload
byte (a verify literal) invalidates the data CRC, so `source` rejects the script
with a data error and NOTHING is flashed. This rewrites data CRC (ih_dcrc @0x18)
then the header CRC (ih_hcrc @0x04, computed with that field zeroed) -- the same
scheme that validates against the stock image.

Usage: fix_script_uimage.py <CUST_PIO.BIN>
Finds the uImage whose name (header+0x20) is "main update script".
"""
import sys, struct, zlib

MAGIC = 0x27051956

def find_script_uimage(buf):
    off = 0
    while True:
        i = buf.find(b"\x27\x05\x19\x56", off)
        if i < 0:
            return None
        name = bytes(buf[i+0x20:i+0x20+18])
        if name == b"main update script":
            return i
        off = i + 4

def main():
    path = sys.argv[1]
    buf = bytearray(open(path, "rb").read())
    h = find_script_uimage(buf)
    if h is None:
        sys.exit("!! 'main update script' uImage not found")
    size = struct.unpack(">I", buf[h+12:h+16])[0]
    old_d = struct.unpack(">I", buf[h+0x18:h+0x1C])[0]
    old_h = struct.unpack(">I", buf[h+0x04:h+0x08])[0]

    new_d = zlib.crc32(bytes(buf[h+64:h+64+size])) & 0xffffffff
    buf[h+0x18:h+0x1C] = struct.pack(">I", new_d)

    hdr = bytearray(buf[h:h+64]); hdr[4:8] = b"\x00\x00\x00\x00"
    new_h = zlib.crc32(bytes(hdr)) & 0xffffffff
    buf[h+0x04:h+0x08] = struct.pack(">I", new_h)

    open(path, "wb").write(buf)
    print(f"[*] main-script uImage @ {h} (0x{h:x}) size={size}")
    print(f"    data CRC 0x{old_d:08x} -> 0x{new_d:08x}")
    print(f"    hdr  CRC 0x{old_h:08x} -> 0x{new_h:08x}")

if __name__ == "__main__":
    main()
