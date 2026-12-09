#!/usr/bin/env python3
"""Recompute the GEMINI container's top-level MD5SUM.

uboot0a's GEMINI parser verifies this BEFORE running any update script: it is the
ASCII md5 of CUST_PIO.BIN[0x400:EOF] (everything after the 1 KB GEMINI header),
stored as 32 lowercase hex chars at header offset 0xEA (right after the "MD5SUM"
tag). The field itself lies in [0,0x400) so it is NOT self-referential. Any edit
to the image body breaks this hash and the device aborts with "data error check"
before flashing. MUST be run LAST, after every other edit (spapp2 payload, verify
literals, table md5, script-uImage CRCs).

Usage: fix_gemini_md5.py <CUST_PIO.BIN>
"""
import sys, hashlib

BODY_START = 0x400
FIELD_OFF  = 0xEA   # 32 ASCII hex chars

def main():
    path = sys.argv[1]
    buf = bytearray(open(path, "rb").read())
    if buf[:6] != b"GEMINI":
        sys.exit("!! not a GEMINI image")
    if bytes(buf[0xE0:0xE6]) != b"MD5SUM":
        sys.exit("!! MD5SUM tag not at 0xE0")
    old = bytes(buf[FIELD_OFF:FIELD_OFF+32]).decode("latin1")
    new = hashlib.md5(bytes(buf[BODY_START:])).hexdigest()
    buf[FIELD_OFF:FIELD_OFF+32] = new.encode("ascii")
    open(path, "wb").write(buf)
    # verify
    chk = hashlib.md5(bytes(buf[BODY_START:])).hexdigest()
    ok = bytes(buf[FIELD_OFF:FIELD_OFF+32]).decode() == chk
    print(f"[*] GEMINI MD5SUM over [0x400,EOF): {old} -> {new}  ({'OK' if ok else 'FAIL'})")

if __name__ == "__main__":
    main()
