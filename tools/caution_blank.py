#!/usr/bin/env python3
"""Apply the "fully black caution screen" edits to libinitial.so (v1.1.08).

Two edits to initial::InitialWidget::retranslateUi():
  * blank the warning text  : NOP the two QLabel::setText calls
  * hide the OK button       : replace cm::TextButton::setText with QWidget::hide()

This does NOT set the timer — do that first with tools/patch.sh (e.g. patch.sh 0), then run
this on the result. See docs/CUSTOMIZE.md.

Offsets are specific to firmware v1.1.08. The script verifies the stock bytes at each site
before writing and refuses to run otherwise, so it won't silently corrupt a different build.

Usage:  caution_blank.py <libinitial.so>   (edits in place)
"""
import sys, struct

# v1.1.08 file offsets (== vaddr; .text VMA equals file offset in this .so)
TITLE_SETTEXT  = 0x17442   # QLabel::setText (title)        -> nop.w
BODY_SETTEXT   = 0x1752C   # QLabel::setText (warning body)  -> nop.w
BUTTON_SETTEXT = 0x175AC   # cm::TextButton::setText (OK)     -> blx QWidget::hide
HIDE_PLT       = 0x15108   # QWidget::hide@plt

NOPW           = struct.pack('<HH', 0xF3AF, 0x8000)   # nop.w, little-endian = af f3 00 80

def enc_blx(src, target):
    pc = (src + 4) & ~3
    imm = target - pc
    S=(imm>>24)&1; i1=(imm>>23)&1; i2=(imm>>22)&1
    imm10H=(imm>>12)&0x3FF; j1=(~i1^S)&1; j2=(~i2^S)&1
    hw1=0xF000|(S<<10)|imm10H
    hw2=0xC000|(j1<<13)|(j2<<11)|((imm>>1)&0x7FE)
    return struct.pack('<HH', hw1, hw2)

def is_blx_to(data, off, target):
    """True if the 4 bytes at off are a BLX to `target` (so we accept either a stock setText
    call or an already-applied patch, but reject unrelated code)."""
    return data[off:off+4] == enc_blx(off, target)

def main():
    path = sys.argv[1]
    d = bytearray(open(path, "rb").read())

    # The two text setters should currently be a setText BLX (0x13ffc) OR already nop.w.
    LABEL_SETTEXT_PLT = 0x13FFC   # QLabel::setText@plt
    for off, name in [(TITLE_SETTEXT, "title"), (BODY_SETTEXT, "warning-body")]:
        cur = bytes(d[off:off+4])
        if cur == NOPW:
            print(f"[=] {name} setText @0x{off:x} already NOP")
        elif cur == enc_blx(off, LABEL_SETTEXT_PLT):
            d[off:off+4] = NOPW
            print(f"[*] {name} setText @0x{off:x} -> nop.w")
        else:
            sys.exit(f"!! unexpected bytes at 0x{off:x} ({cur.hex()}); not a known v1.1.08 "
                     f"libinitial.so — aborting")

    # The button setter should be cm::TextButton::setText (0x15050) OR already hide().
    BUTTON_SETTEXT_PLT = 0x15050
    cur = bytes(d[BUTTON_SETTEXT:BUTTON_SETTEXT+4])
    hide = enc_blx(BUTTON_SETTEXT, HIDE_PLT)
    if cur == hide:
        print(f"[=] OK button @0x{BUTTON_SETTEXT:x} already hide()")
    elif cur == enc_blx(BUTTON_SETTEXT, BUTTON_SETTEXT_PLT):
        d[BUTTON_SETTEXT:BUTTON_SETTEXT+4] = hide
        print(f"[*] OK button setText @0x{BUTTON_SETTEXT:x} -> blx QWidget::hide ({hide.hex()})")
    else:
        sys.exit(f"!! unexpected bytes at 0x{BUTTON_SETTEXT:x} ({cur.hex()}) — aborting")

    open(path, "wb").write(d)
    print(f"[done] {path} — caution screen will be blank (remember to set the timer with patch.sh)")

if __name__ == "__main__":
    main()
