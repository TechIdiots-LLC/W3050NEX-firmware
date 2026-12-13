#!/usr/bin/env python3
"""Generate CUST_PIO.md5 (the app-side firmware-update gate).

The head-unit app's mcuupdate::MainWidget::checkMd5sum() computes:

    expected = md5( SALT + QString(md5(CUST_PIO.BIN)) ).toHex()

and compares it to the contents of CUST_PIO.md5 on the stick. If they differ it
shows "md5sum error" (surfaced to the user as "data check error") and aborts
BEFORE flashing. SALT = "Techwinsz#*0825"; QString(QByteArray) is Qt fromUtf8,
which Python's bytes.decode('utf-8','replace') reproduces for this input
(verified: it regenerates the stock 1.1.08 value 5d7eef0f...).

Usage: gen_cust_md5.py <CUST_PIO.BIN> [<out CUST_PIO.md5>]
If out is omitted, writes <dir>/CUST_PIO.md5 next to the BIN.
"""
import sys, hashlib, os

SALT = "Techwinsz#*0825"

def qt_fromutf8(raw):
    """Reproduce Qt5 QString::fromUtf8 on arbitrary bytes, including its replacement
    behaviour. NOTE: this is NOT the same as Python's bytes.decode('utf-8','replace').
    On an invalid multibyte sequence Qt consumes only the LEAD byte and reprocesses the
    continuation bytes it peeked (so a lead + valid-continuation + non-continuation yields
    TWO U+FFFD, not one). Python's maximal-subpart rule yields one, which produces a wrong
    CUST_PIO.md5 for some image hashes (observed 2026-12-08)."""
    out = []
    i, n = 0, len(raw)
    while i < n:
        b = raw[i]
        if b < 0x80:
            out.append(b); i += 1; continue
        if b < 0xC0 or b > 0xF4:           # stray continuation or invalid lead
            out.append(0xFFFD); i += 1; continue
        if b < 0xE0:   need, uc, mn = 1, b & 0x1F, 0x80
        elif b < 0xF0: need, uc, mn = 2, b & 0x0F, 0x800
        else:          need, uc, mn = 3, b & 0x07, 0x10000
        j, ok = i + 1, True
        for _ in range(need):              # peek continuations; do not consume on error
            if j >= n or (raw[j] & 0xC0) != 0x80:
                ok = False; break
            uc = (uc << 6) | (raw[j] & 0x3F); j += 1
        if not ok or uc < mn or 0xD800 <= uc <= 0xDFFF or uc > 0x10FFFF:
            out.append(0xFFFD); i += 1; continue   # Qt: U+FFFD, advance past LEAD only
        out.append(uc); i = j
    return ''.join(chr(c) for c in out)

def cust_md5(bin_path):
    raw = hashlib.md5(open(bin_path, "rb").read()).digest()
    s = SALT + qt_fromutf8(raw)
    return hashlib.md5(s.encode("utf-8")).hexdigest()

def main():
    binp = sys.argv[1]
    outp = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(binp), "CUST_PIO.md5")
    raw = hashlib.md5(open(binp, "rb").read()).digest()
    val = cust_md5(binp)
    with open(outp, "w", newline="") as f:
        f.write(val + "\n")           # stock format: 32 hex + LF = 33 bytes
    print(f"[*] md5(BIN)      = {raw.hex()}")
    print(f"[*] CUST_PIO.md5  = {val}  -> {outp}")
    if 0 in raw:
        # The app builds QString from the QByteArray md5 via a const char* path, so it TRUNCATES at
        # the first NUL byte; our salted hash would then disagree -> "data check error" (unit rejects
        # it BEFORE flashing). mksquashfs is non-deterministic, so just rebuild to get a null-free md5.
        print(f"[!] WARNING: md5(BIN) contains a NUL byte (offset {raw.index(0)}). This CUST_PIO.md5 will"
              f" likely FAIL the unit's data-check gate. REBUILD until md5(BIN) has no 00 byte.", file=sys.stderr)

if __name__ == "__main__":
    main()
