# Deriving the constants yourself

Every offset, hash scope and magic value in this project was recovered from the firmware
package by hand. This document shows **how**, so you can redo it on a firmware version or a
model we have never seen, instead of trusting numbers from a stranger's write-up.

> **Read this before you copy any offset from these docs.** Offsets change with every firmware
> release. A number that is right for v1.1.08 and wrong for yours will produce an image the unit
> either rejects or — worse — accepts and then fails to boot. The method below is the durable
> part; the numbers are disposable.

Everything here runs in a Linux environment (WSL Ubuntu is fine on Windows):

```sh
sudo apt install squashfs-tools binutils-multiarch xxd python3
```

`objdump` from `binutils-multiarch` disassembles the 32-bit ARM libraries. Nothing here needs
the radio — all of it is static analysis of a file you downloaded from Pioneer.

---

## 0. The ground rule: prove your method on stock first

Almost every derivation below can be checked against the **unmodified** package before you rely
on it. If your parser, your hash scope or your salted-MD5 implementation reproduces a value that
is *already* in the stock file, your method is right. If it doesn't, you have a bug — and finding
it now costs nothing, whereas finding it after a flash costs a trip to the car.

Do this for every single gate. It is the whole reason this project never bricked a unit on a
checksum mistake.

---

## 1. Map the GEMINI container

`CUST_PIO.BIN` opens with the ASCII magic `GEMINI`. The fields you need:

| Offset | Contents |
|---|---|
| `0x40` | version string, e.g. `PIO_WS02_1.1.08` |
| `0xE0` | the tag `MD5SUM` |
| `0xEA` | 32 ASCII hex chars — the image-body hash (see §9b) |
| `0x400` | `PIO_ISP_image` signature string |
| `0xC80` | partition table, one `0x80`-byte entry per partition |

Each table entry holds the partition name at `+0x00`, its stored MD5 as 32 ASCII chars at
`+0x20`, its file offset (`f1`) at `+0x44`, and its size (`f2`) at `+0x48`. Dump it:

```sh
python3 - <<'PY'
import struct
d=open("update/CUST_PIO.BIN","rb").read()
off=0xC80
while off < 0x2000:
    name=d[off:off+16].split(b'\x00')[0].decode('latin1','replace')
    if not name: break
    f1,f2=struct.unpack_from('<I',d,off+0x44)[0],struct.unpack_from('<I',d,off+0x48)[0]
    print(f"{name:14s} f1={f1:>10} f2={f2:>10} md5={d[off+0x20:off+0x40].decode('latin1')}")
    off+=0x80
PY
```

Two facts worth internalising, because they cause most of the wasted time:

- **Payloads start 1024 bytes into the partition**, not at `f1`. The squashfs magic `hsqs` and
  the uImage magic `0x27051956` both sit at `f1 + 1024`. Every hash scope uses `f1 + 1024` too.
- The table lists only the **side-2** partition set. That does *not* mean updates write side 2 —
  see [`FINDINGS.md`](FINDINGS.md) "Which side does an update write?". Do not infer the physical
  target from these names; it is the trap that produced a wrong claim in this repo for days.

## 2. Extract the application filesystem

The UI lives in `spapp2.`. Carve it from `f1 + 1024` and unpack:

```sh
F1=68698112        # <-- your own value from §1
dd if=update/CUST_PIO.BIN bs=1M iflag=skip_bytes,count_bytes \
   skip=$((F1+1024)) count=77556736 of=spapp2.sqfs
unsquashfs -d spapp2 spapp2.sqfs
```

Or, in one step, let `unsquashfs` seek for you — this is what the tools in `tools/` do:

```sh
unsquashfs -o $((F1+1024)) -d spapp2 update/CUST_PIO.BIN
```

Note the compression settings for later (`unsquashfs -s` prints them). On v1.1.08 it is LZO with
32 KB blocks; a rebuild with different settings will not mount.

## 3. Confirm that offsets equal addresses

Before trusting any file offset as a code address, check the library's first LOAD segment:

```sh
readelf -l spapp2/technbwin/plugins/libinitial.so | grep -A1 LOAD
```

If the first LOAD maps virtual address `0x00000000` at file offset `0x0` ("delta-0"), then file
offset == vaddr for everything in `.text`/`.rodata`, and you can patch at the offset `objdump`
prints. All three libraries this project touches are delta-0 on v1.1.08 — **verify it on yours**,
because every patch offset depends on it.

## 4. Find the caution timer

The libraries are **not fully stripped**, so symbols are your friend. The caution page is a Qt
widget and the dismiss delay is a one-shot `QTimer`:

```sh
objdump -d spapp2/technbwin/plugins/libinitial.so \
  | grep -nE 'movw r1, #7000|QTimer5startEi'
```

The `MOVW r1, #7000` immediately preceding the `QTimer::start(int)` call is the delay. Confirm
there is exactly one — `grep -c` the disassembly for `#7000`. If a future firmware uses a
different default, search for the `MOVW` feeding `QTimer::start` rather than the literal 7000.

## 5. Find the code that really sets the text

This is where intuition fails. There are **two** `retranslateUi` functions:

```sh
objdump -T spapp2/technbwin/plugins/libinitial.so | grep -i retranslate
```

- `Ui_c20_004_startup_caution::retranslateUi(QWidget*)` — the uic-generated one. It only sets
  **designer placeholder** text and is overwritten at runtime. Patching it changes nothing
  visible. (This cost a flash to discover.)
- `initial::InitialWidget::retranslateUi()` — the **real** one. It switches the stacked widget to
  the caution page, sets the palette, then calls the unit's own `Translator::translate(int)` and
  feeds the result to `QLabel::setText` for the title and body, and to `cm::TextButton::setText`
  for the OK button.

Disassemble the real one and list its calls in order:

```sh
objdump -d spapp2/technbwin/plugins/libinitial.so \
  | sed -n '/<_ZN7initial13InitialWidget13retranslateUiEv>:/,/^$/p' \
  | grep -E 'blx|bl ' 
```

You are looking for three `setText` calls: two `QLabel::setText` (title, body) and one
`cm::TextButton::setText` (the OK button). Note each one's **file offset** — those are your patch
sites. The general lesson: when a UI string won't go away, find who sets it *at runtime*, not who
set it in the designer.

## 6. Find the OK button's call site — and understand the choice

The third `setText` in §5 is the OK button. On v1.1.08 it is at `0x175ac`. This single 4-byte
instruction is the most consequential choice in the whole project, so derive it deliberately:

```sh
xxd -s 0x175ac -l 4 spapp2/technbwin/plugins/libinitial.so   # your offset from §5
```

To *hide* the button you retarget that `blx` at `QWidget::hide`. Find the PLT address:

```sh
objdump -d spapp2/technbwin/plugins/libinitial.so | grep -E 'QWidget4hideEv@plt|TextButton7setText'
```

Then encode the new `blx` with `tools/thumb_blx.py <src_vaddr> <target_vaddr>`, which
self-validates against two real `blx` calls in the same binary before printing bytes. **Always
re-encode; never copy the bytes** — Thumb-2 `BL/BLX` is address-relative, so a value lifted from
another firmware points somewhere random.

See [`CUSTOMIZE.md`](CUSTOMIZE.md) §3 for why you very likely want the **`nop.w`** option here
instead of `hide`, and the factory-reset lockout that motivates it.

## 7. Find the reverse-guideline pen width

```sh
objdump -d spapp2/technbwin/plugins/libcamera.so \
  | sed -n '/drawLine.*paintEvent/,/^$/p' | grep -E 'QPen|setWidth|movs r1'
```

The `movs r1, #3` just before `QPen::setWidth` is the line thickness. Only the **immediate byte**
changes (`0x16244` on v1.1.08), so this is a genuine one-byte patch. Confirm you have the live
reverse overlay and not the settings-page editor: the live one is a child of
`camera::CameraIntrWidget`, the editor is `RearCameraEdit`. They share `drawLine`, which is why
the thickness edit reaches both.

## 8. Find the "always parked" site

```sh
objdump -d spapp2/technbwin/lib/libcommon.so.1.0.0 \
  | grep -n 'onParkingStateChanged' 
```

`cm::T4TransferStation::onParkingStateChanged` caches the parking state that
`getRestrictionState` later reads. Forcing the cached value to 2 ("parked") is a narrow,
survivable change.

> **Do not** patch `getRestrictionState()` to return 0. That is the broad "nothing is restricted"
> override, and it **bootloops the unit** — it is the patch that bricked `combined-v1`
> (see [`RECOVERY.md`](RECOVERY.md)). The narrow cache patch is safe; the global override is not.

## 9. Derive the five integrity gates

The package carries **no public-key signature**. It is protected by five MD5/CRC32 checks, one of
them salted. All five must agree with your modified file or the update is refused. Derive each
one's *scope* yourself and confirm it reproduces the stock value (§0).

### 9a. The 37 `spapp2` chunk hashes

The updater writes `spapp2` in 2 MB chunks, reads each one back from NAND, and compares its MD5
to a literal baked into the update script (`if test "$md5sum_value" = <hash>`). Find them:

```sh
strings -a update/CUST_PIO.BIN | grep -c 'md5sum_value'
```

The scope is measured from **`f1 + 1024`**, not `f1` — 36 full `0x200000` chunks plus a final
short one. Verify by recomputing chunk 0 of the **stock** file and matching it to the first
literal; if it doesn't match, your base offset is wrong, and that single mistake invalidates all
37. (This was the single most expensive detail in the project: an early build used `f1` and was
rejected at the per-partition verify.)

### 9b. GEMINI partition-table MD5 and image MD5SUM

Two separate hashes, two different scopes:

- Partition-table MD5 for `spapp2` (at `0xFA0` on v1.1.08) = `md5(file[f1+1024 : f1+1024+f2])`
- Image `MD5SUM` at `0xEA` = `md5(file[0x400 : EOF])`

Confirm both against the stock file before you ever write them. The image `MD5SUM` covers
everything else you changed, so it must be recomputed **last**.

### 9c. The update-script uImage CRC32s

The "main update script" is a legacy **uImage** (magic `0x27051956`), not plain text. Locate it:

```sh
python3 - <<'PY'
d=open("update/CUST_PIO.BIN","rb").read()
i=0
while True:
    i=d.find(b'\x27\x05\x19\x56', i+1)
    if i<0: break
    name=d[i+32:i+64].split(b'\x00')[0].decode('latin1','replace')
    print(hex(i), name)
PY
```

U-Boot checks the header CRC32 (header `+0x04`) and the data CRC32 (header `+0x18`). Editing the
chunk hashes in 9a changes the script bytes, so both are stale. Recompute data CRC over `ih_size`
(header `+0x0C`) bytes of payload, then the header CRC over the 64-byte header with its own CRC
field zeroed.

### 9d. `CUST_PIO.md5` — deriving the salt

This is the gate that isn't in the BIN at all, and the one people get stuck on. Before the unit
reboots to flash, the Settings-menu app reads the separate `CUST_PIO.md5` file and compares it to
a **salted** hash of the whole `.BIN`. A plain `md5sum` of the BIN will never match, and the
failure looks like **"data check error"** about a second into "Reading…".

Here is how to recover the formula from the app, rather than taking our word for it.

**Step 1 — find the library that gates the update.** The update UI is the `mcuupdate` plugin:

```sh
objdump -T spapp2/technbwin/plugins/libmcuupdate.so | grep -i 'md5\|signature'
```

You will see `mcuupdate::MainWidget::checkMd5sum`. (`checkSignature` is a separate, much weaker
check — it only verifies the `PIO_ISP_image` / `PIO_WS02` version strings, and passes unchanged.)

**Step 2 — find where a hash is actually computed.** Rather than chase call graphs, look for the
Qt crypto imports and see which code uses them:

```sh
objdump -d spapp2/technbwin/plugins/libmcuupdate.so \
  | grep -oE '<_ZN?K?1?8?(QCryptographicHash|QString8fromUtf8|10QByteArray5toHex)[^>]*@plt>' \
  | sort -u
```

Then disassemble around each call site until you find the one that constructs a
`QCryptographicHash(Md5)`, calls `addData`, `result`, and `toHex`. On v1.1.08 that code sits
around `0x14742`.

**Step 3 — read the string it prepends.** The salt is loaded PC-relative, so `objdump` will not
annotate it. The pattern is a literal-pool `ldr` followed by `add rN, pc`, where the literal is an
*offset*: `target = (address_of_add + 4) + literal`. Resolve every such pair and see which lands
in `.rodata`:

```sh
python3 - <<'PY'
import struct
d=open("spapp2/technbwin/plugins/libmcuupdate.so","rb").read()
TEXT_END=0x1b108          # end of the first LOAD segment, from readelf -l
for P in range(0, TEXT_END-4, 2):
    V=struct.unpack_from('<I',d,P)[0]
    if not (0 < V < TEXT_END): continue
    A=P                                   # candidate pool slot
    for site in range(max(0,P-0x1000), P, 2):
        hw=struct.unpack_from('<H',d,site)[0]
        if 0x4478 <= hw <= 0x447f and (site+4)+V < TEXT_END:
            t=(site+4)+V
            s=d[t:d.find(b'\x00',t)]
            if 6 < len(s) < 40 and all(32 <= c < 127 for c in s):
                print(f"add r{hw&7},pc @0x{site:x}  lit 0x{V:x} @0x{P:x}  -> 0x{t:x}  {s!r}")
            break
PY
```

The short printable string that comes out next to the crypto calls is the salt. On v1.1.08 it is
`Techwinsz#*0825`, stored at `0x17c3a`. You can sanity-check that it exists at all with a plain
`strings -a -t x libmcuupdate.so | grep -i techwin`, but finding it *via the code* is what proves
it is the salt and not just some string.

**Step 4 — note the `QString` conversion.** The raw 16 digest bytes are turned into a Qt string
(`QString::fromUtf8`) before the second hash. So the formula is:

```
CUST_PIO.md5 = md5( "<salt>" + QString::fromUtf8( raw 16 bytes of md5(CUST_PIO.BIN) ) )
```

**Step 5 — verify against the stock pair.** This is the whole point of §0: the stock
`md5(CUST_PIO.BIN)` must map, through your implementation, to the stock `CUST_PIO.md5` that
shipped in the ZIP. If it does, your implementation is right.

Two traps live in step 4, both discovered the hard way:

1. **Qt's UTF-8 decoder is not Python's.** On an invalid multi-byte sequence (lead byte, valid
   continuation, then a non-continuation — e.g. `e8 90 6a`), Qt5 emits `U+FFFD`, consumes only
   the **lead** byte, and reprocesses the continuation, yielding a *second* `U+FFFD`. Python's
   maximal-subpart rule emits one. Random digests hit this often enough that it will bite you.
   `tools/gen_cust_md5.py` reproduces Qt exactly.
2. **A NUL byte in the digest truncates the string.** If `md5(CUST_PIO.BIN)` contains a `0x00`
   byte, the unit's `QString` stops there and the computed hash can never agree, so the package
   is rejected with "data check error" no matter how correct your maths is. There is no patch for
   this — just **rebuild until the digest is NUL-free**. Because `mksquashfs` stamps a build time
   into the superblock, every rebuild yields a different BIN and therefore a different digest, so
   one or two retries always clears it. `tools/gen_cust_md5.py` warns when it sees this.

## 10. Before you flash

Re-read [`SAFETY.md`](SAFETY.md). Then confirm, for your own build:

- [ ] Every offset in §4–§8 was re-derived from **your** `.so` files, not copied from here.
- [ ] `readelf -l` confirmed delta-0 for every library you patched (§3).
- [ ] Your rebuilt squashfs is **no larger** than `f2 - 1024`; stock fills the partition to
      within a few hundred bytes, so there is almost no slack.
- [ ] All five gates in §9 reproduce the **stock** values when run against the stock file.
- [ ] `md5(CUST_PIO.BIN)` of your build contains no `0x00` byte.
- [ ] You have the untouched stock package, and you have decided whether to flash it first so
      the spare A/B side holds stock ([`SAFETY.md`](SAFETY.md) "Recovery").
