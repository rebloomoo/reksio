#!/usr/bin/env python3
"""makes third_party/launcher-font/lato16.fnt, the launcher's font in the game's .fnt form, from a
Lato-Regular.ttf (SIL OFL), and with a third name loading.json, the same letters for the page's
"downloading..." before the wasm is there. only run again to change the font; needs Pillow
usage: mkfont.py Lato-Regular.ttf out.fnt [loading.json]"""
import struct, sys

if len(sys.argv) < 3 or sys.argv[1] in ("-h", "--help"):
    print(__doc__)
    sys.exit(0)
from PIL import Image, ImageDraw, ImageFont

SIZE, H, CELL = 16, 20, 18
# "_" and the middle dot last (a save state's scene and its line, gamebox.h): the letters before keep their cells
letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.,-/:()" + "óąćęłńśżźÓŁŚŻ©" + "_·"
font = ImageFont.truetype(sys.argv[1], SIZE)
n = len(letters)
w = n * CELL
alpha = Image.new("L", (w, H), 0)
d = ImageDraw.Draw(alpha)
left, right = [], []
for i, c in enumerate(letters):
    d.text((i * CELL + 2, 0), c, font=font, fill=255)
    adv = font.getlength(c)
    # the cell's inked run, the pen's advance as its width
    left.append(2)
    right.append(CELL - 2 - max(1, round(adv)))
kerning = bytes(n * n)
out = b"FNT\0" + struct.pack("<iiii", w, H, 16, n)
out += letters.encode("cp1250") + kerning + bytes(left) + bytes(right)
out += b"\xff\xff" * (w * H) + alpha.tobytes()
open(sys.argv[2], "wb").write(out)

if len(sys.argv) > 3:
    import base64, io, json
    page = "downlaig. 0123456789%"
    strip = Image.new("L", (len(page) * CELL, H), 0)
    d = ImageDraw.Draw(strip)
    for i, c in enumerate(page):
        d.text((i * CELL + 2, 0), c, font=font, fill=255)
    glyphs = {}
    top, bottom = H, 0
    for i, c in enumerate(page):
        box = strip.crop((i * CELL, 0, (i + 1) * CELL, H)).getbbox()
        # the pen's advance, then where its ink runs from the pen
        glyphs[c] = [round(font.getlength(c)), (box[0] - 2, box[2] - 2) if box else (0, 0)]
        if box and c in "dg":
            top, bottom = min(top, box[1]), max(bottom, box[3])
    png = Image.new("RGBA", strip.size, (255, 255, 255, 0))
    png.putalpha(strip)
    b = io.BytesIO()
    png.save(b, "PNG", optimize=True)
    json.dump({"cell": CELL, "h": H, "top": top, "bottom": bottom, "letters": page, "glyphs": glyphs,
               "png": base64.b64encode(b.getvalue()).decode()}, open(sys.argv[3], "w"), separators=(",", ":"))
