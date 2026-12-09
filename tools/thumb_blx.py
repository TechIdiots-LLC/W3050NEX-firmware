#!/usr/bin/env python3
"""Encode a Thumb-2 BLX (T2) instruction for an ARM `.so`.

Used to inject a call (e.g. replace a patched-out setText with QWidget::hide) at a known
address. BLX is address-relative, so the bytes depend on the instruction's location.

Usage:  thumb_blx.py <src_vaddr_hex> <target_vaddr_hex> [libinitial.so]
  src     : virtual address of the 32-bit BLX instruction you are writing
  target  : virtual address of the PLT stub to call (must be 4-byte aligned)
  lib     : optional; if given, self-validates the encoder against two real BLX calls in it
            before printing (recommended)

Prints the 4 little-endian bytes to write at <src>.

Note: for libinitial.so the .text VMA equals its file offset, so <src> is both the vaddr and
the file offset to patch.
"""
import sys, struct

def enc_blx(src, target):
    pc = (src + 4) & ~3                 # Align(PC, 4)
    imm = target - pc
    if imm % 4:
        raise ValueError("BLX target offset must be a multiple of 4")
    S   = (imm >> 24) & 1
    i1  = (imm >> 23) & 1
    i2  = (imm >> 22) & 1
    imm10H = (imm >> 12) & 0x3FF
    j1 = (~i1 ^ S) & 1                  # I1 = NOT(J1 EOR S)  =>  J1 = NOT(I1) EOR S
    j2 = (~i2 ^ S) & 1
    hw1 = 0xF000 | (S << 10) | imm10H
    hw2 = 0xC000 | (j1 << 13) | (j2 << 11) | ((imm >> 1) & 0x7FE)   # imm10L in bits [10:1]
    return struct.pack('<HH', hw1, hw2)

def _selftest(lib):
    d = open(lib, "rb").read()
    import re
    # pull two existing `blx <addr> <name@plt>` calls out of objdump and check we reproduce them
    import subprocess
    out = subprocess.run(["objdump", "-d", lib], capture_output=True, text=True).stdout
    rx = re.compile(r'^\s*([0-9a-f]+):\s+[0-9a-f]{4}\s+[0-9a-f]{4}\s+blx\s+([0-9a-f]+) <[^>]+@plt>', re.M)
    checked = 0
    for m in rx.finditer(out):
        src = int(m.group(1), 16); tgt = int(m.group(2), 16)
        if src + 4 > len(d):
            continue
        if enc_blx(src, tgt) == d[src:src+4]:
            checked += 1
        else:
            raise SystemExit(f"!! self-test FAILED at 0x{src:x} -> 0x{tgt:x}")
        if checked >= 3:
            break
    if checked == 0:
        raise SystemExit("!! no BLX calls found to self-test against")
    print(f"[self-test OK against {checked} real calls]")

def main():
    src = int(sys.argv[1], 16)
    tgt = int(sys.argv[2], 16)
    if len(sys.argv) > 3:
        _selftest(sys.argv[3])
    print(enc_blx(src, tgt).hex())

if __name__ == "__main__":
    main()
