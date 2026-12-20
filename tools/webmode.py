#!/usr/bin/env python3
"""trims build/web/dist for a host that only serves files (github pages, python -m http.server, tools/serve.py).

usage: webmode.py DIST

what a scene reads before its first picture comes from its start pack (data/*/packs/*.bmz), so the loose copies of
what the packs hold go; every other file stays a file
  -h, --help  this text
"""
import os
import struct
import sys
import zlib


def pack_names(path):
    # web/bundle.js: "BMZ1" and a raw deflate stream of "BMB1", per file u32 name length, name, u32 size,
    # 16 hash chars, data; u32 0 at the end
    d = open(path, 'rb').read()
    if d[:4] != b'BMZ1':
        sys.exit('%s: not a pack' % path)
    b = zlib.decompress(d[4:], -15)
    at, out = 4, []
    while True:
        n = struct.unpack('<I', b[at:at + 4])[0]
        at += 4
        if n == 0:
            return out
        out.append(b[at:at + n].decode('utf-8'))
        at += n
        size = struct.unpack('<I', b[at:at + 4])[0]
        at += 4 + 16 + size


def main():
    if '-h' in sys.argv[1:] or '--help' in sys.argv[1:] or len(sys.argv) != 2:
        print(__doc__.strip())
        return 0 if '-h' in sys.argv[1:] or '--help' in sys.argv[1:] else 2
    dist = sys.argv[1]
    data = os.path.join(dist, 'data')
    packs = [os.path.join(data, g, 'packs') for g in sorted(os.listdir(data)) if os.path.isdir(os.path.join(data, g, 'packs'))]
    held = set()
    for p in packs:
        for f in os.listdir(p):
            if f.endswith('.bmz'):
                held.update(pack_names(os.path.join(p, f)))
    # the launcher reads its files by their own urls, a game's file among them (its hover sound)
    try:
        with open(os.path.join(data, 'launcher', 'index.txt'), encoding='utf-8') as f:
            held -= {l.rstrip('\r\n').split('\t')[1] for l in f if l.count('\t') >= 1}
    except OSError:
        pass
    gone = 0
    for name in sorted(held):
        f = os.path.join(data, name)
        if os.path.isfile(f):
            os.remove(f)
            gone += 1
    print('webmode: %d loose files the packs hold out' % gone)
    return 0


if __name__ == '__main__':
    sys.exit(main())
