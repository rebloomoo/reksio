#!/usr/bin/env python3
"""a game that draws the window's cursor into the picture (GameProfile::drawnCursor): the native runner, sdl's
dummy video driver, a scripted move to a point, and the last picture that went to the window has one of the
game's cursors (cursors.dat of the packed data) there, every opaque pixel of it, its hotspot on the point.

usage: drawncursor_test.py BLOOMOO DATA GAME [X Y]
exits 77 (skipped) when DATA has no packed GAME with cursors.dat. ctest runs it as drawncursor_<game>.

example:
  python3 -I tests/shell/drawncursor_test.py build/mac/bloomoo build/mac/data riu
"""
import os, struct, subprocess, sys, tempfile, zlib

if len(sys.argv) < 4 or '-h' in sys.argv or '--help' in sys.argv:
    print(__doc__.strip())
    sys.exit(0 if '-h' in sys.argv or '--help' in sys.argv else 2)
binary, data, game = sys.argv[1:4]
px_, py_ = (int(sys.argv[4]), int(sys.argv[5])) if len(sys.argv) > 5 else (300, 250)


def cursors():
    idx = os.path.join(data, game, 'index.txt')
    if not os.path.isfile(idx):
        return None
    for line in open(idx, encoding='utf-8'):
        f = line.rstrip('\n').split('\t')
        if f[0] == 'cursors.dat':
            d = open(os.path.join(data, f[1]), 'rb').read()
            break
    else:
        return None
    # cursors.dat (formats/cursor.h): "BMCU", count, then id, w, h, hot x, hot y and rgba each
    assert d[:4] == b'BMCU'
    out, o = {}, 8
    for _ in range(struct.unpack_from('<I', d, 4)[0]):
        cid, w, h, hx, hy = struct.unpack_from('<IHHHH', d, o)
        o += 12
        out[cid] = (w, h, hx, hy, d[o:o + w * h * 4])
        o += w * h * 4
    return out


def png_rgba(path):
    # formats::encodePng's output: 8 bit rgba, one IDAT stream; the five filters undone
    d = open(path, 'rb').read()
    o, idat, w, h = 8, b'', 0, 0
    while o < len(d):
        n, t = struct.unpack_from('>I4s', d, o)
        c = d[o + 8:o + 8 + n]
        if t == b'IHDR':
            w, h, depth, ctype = struct.unpack_from('>IIBB', c)
            assert depth == 8 and ctype == 6, (depth, ctype)
        elif t == b'IDAT':
            idat += c
        o += 12 + n
    raw, stride, rows, prev = zlib.decompress(idat), w * 4, [], bytearray(w * 4)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - 4] if i >= 4 else 0
            b = prev[i]
            c = prev[i - 4] if i >= 4 else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return w, h, rows


cs = cursors()
if not cs:
    print(f'no packed {game} with cursors.dat in {data}, skipped')
    sys.exit(77)
with tempfile.TemporaryDirectory() as t:
    shots, save = os.path.join(t, 'shots'), os.path.join(t, 'save')
    os.makedirs(shots)
    os.makedirs(save)
    env = dict(os.environ, SDL_VIDEO_DRIVER='dummy', SDL_VIDEODRIVER='dummy', SDL_AUDIO_DRIVER='dummy',
               SDL_AUDIODRIVER='dummy', BLOOMOO_PRESENTSHOTS=shots, BLOOMOO_SETTINGS=os.path.join(t, 'settings.ini'))
    r = subprocess.run([binary, '--data', data, '--game', game, '--save', save, '--frames', '240', '--events',
                        f'120:move:{px_},{py_}'], env=env, capture_output=True, text=True, timeout=600)
    if r.returncode != 0:
        print(r.stdout, r.stderr)
        sys.exit(f'{game}: the runner exited {r.returncode}')
    names = sorted((n for n in os.listdir(shots) if n.endswith('.png')), key=lambda n: int(n[:-4]))
    if not names:
        sys.exit(f'{game}: no picture went to the window')
    w, h, rows = png_rgba(os.path.join(shots, names[-1]))
    found = []
    for cid, (cw, ch, hx, hy, rgba) in sorted(cs.items()):
        opaque = wrong = 0
        for cy in range(ch):
            for cx in range(cw):
                o = (cy * cw + cx) * 4
                x, y = px_ - hx + cx, py_ - hy + cy
                if not rgba[o + 3] or not (0 <= x < w and 0 <= y < h):
                    continue
                opaque += 1
                q = rows[y][x * 4:x * 4 + 3]
                if any(abs(q[k] - rgba[o + k]) > 8 for k in range(3)):
                    wrong += 1
        print(f'{game}: cursor {cid}: {wrong} of {opaque} opaque pixels not in the picture at {px_},{py_}')
        if opaque > 50 and wrong == 0:
            found.append(cid)
    if not found:
        sys.exit(f'{game}: none of the cursors drawn at {px_},{py_} in {names[-1]}')
    print(f'{game}: cursor {found[0]} drawn at {px_},{py_}')
