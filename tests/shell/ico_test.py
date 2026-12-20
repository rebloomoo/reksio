#!/usr/bin/env python3
"""usage: ico_test.py MKICONS GAME_DIR
checks the windows icon tools/mkicons --ico makes from GAME_DIR's exe: a .ico of 16, 32 and 48 pixel
32 bit dibs and a 256 pixel png, every entry inside the file. exits 77 without the game's exe.

  -h, --help  this text
"""
import os
import struct
import subprocess
import sys
import tempfile

if len(sys.argv) > 1 and sys.argv[1] in ("-h", "--help"):
    print(__doc__.strip())
    sys.exit(0)
if len(sys.argv) != 3:
    print(__doc__.strip(), file=sys.stderr)
    sys.exit(1)
mkicons, game = sys.argv[1], sys.argv[2]
exe = os.path.join(game, "nemo.exe")
if not os.path.isfile(exe):
    print("no " + exe)
    sys.exit(77)
with tempfile.TemporaryDirectory() as tmp:
    out = os.path.join(tmp, "t.ico")
    subprocess.run([mkicons, "--ico", exe, out], check=True, stdout=subprocess.DEVNULL)
    d = open(out, "rb").read()
fails = []
reserved, kind, count = struct.unpack("<HHH", d[:6])
if (reserved, kind, count) != (0, 1, 4):
    fails.append("header %r" % ((reserved, kind, count),))
end = 6 + 16 * count
for i, size in enumerate((16, 32, 48, 256)):
    w, h, colors, zero, planes, bpp, n, off = struct.unpack("<BBBBHHII", d[6 + 16 * i:22 + 16 * i])
    if (w, h) != (size & 0xff, size & 0xff) or (planes, bpp) != (1, 32):
        fails.append("entry %d: %r" % (size, (w, h, planes, bpp)))
    if off != end or off + n > len(d):
        fails.append("entry %d: bytes %d at %d, file %d" % (size, n, off, len(d)))
    end = off + n
    body = d[off:off + n]
    if size == 256:
        if body[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", body[16:24]) != (256, 256):
            fails.append("entry 256: not a 256 pixel png")
    else:
        head = struct.unpack("<IiiHH", body[:16])
        # the dib's height counts the mask's rows too
        if head != (40, size, size * 2, 1, 32) or n != 40 + size * size * 4 + (size + 31) // 32 * 4 * size:
            fails.append("entry %d: dib %r, %d bytes" % (size, head, n))
        elif not any(body[40 + 3:40 + size * size * 4:4]):
            fails.append("entry %d: all clear" % size)
if end != len(d):
    fails.append("file %d bytes, entries end at %d" % (len(d), end))
for f in fails:
    print("FAIL " + f)
if not fails:
    print("ico_test ok")
sys.exit(1 if fails else 0)
