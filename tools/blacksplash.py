#!/usr/bin/env python3
"""ios shows a launch image only for its exact screen size, and white or a picture of the last run
otherwise: pure black ones for every current iphone and ipad, each way round, one bit a pixel.

usage: blacksplash.py --tags       the <link> lines for web/index.html
       blacksplash.py OUT_DIR      the images, OUT_DIR/splash-WIDTHxHEIGHT.png
"""
import os
import struct
import sys
import zlib

# css points and pixel ratio of each screen
SCREENS = [
    (320, 568, 2), (375, 667, 2), (414, 736, 3), (375, 812, 3), (414, 896, 2), (414, 896, 3),
    (390, 844, 3), (393, 852, 3), (428, 926, 3), (430, 932, 3), (402, 874, 3), (440, 956, 3),
    (420, 912, 3),
    (768, 1024, 2), (810, 1080, 2), (744, 1133, 2), (820, 1180, 2), (834, 1112, 2), (834, 1194, 2),
    (834, 1210, 2), (1024, 1366, 2), (1032, 1376, 2),
]


def png(w, h):
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    row = b"\0" + b"\0" * ((w + 7) // 8)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 1, 0, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(row * h, 9)) + chunk(b"IEND", b""))


def sizes():
    for w, h, r in SCREENS:
        yield w, h, r, "portrait", w * r, h * r
        yield w, h, r, "landscape", h * r, w * r


if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
    print(__doc__.strip())
    sys.exit(0 if len(sys.argv) == 2 else 2)
if sys.argv[1] == "--tags":
    for w, h, r, o, pw, ph in sizes():
        print('<link rel="apple-touch-startup-image" href="splash-%dx%d.png" media="(device-width: %dpx) and '
              '(device-height: %dpx) and (-webkit-device-pixel-ratio: %d) and (orientation: %s)">' % (pw, ph, w, h, r, o))
else:
    for w, h, r, o, pw, ph in sizes():
        with open(os.path.join(sys.argv[1], "splash-%dx%d.png" % (pw, ph)), "wb") as f:
            f.write(png(pw, ph))
