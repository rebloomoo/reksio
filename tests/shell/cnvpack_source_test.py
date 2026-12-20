#!/usr/bin/env python3
"""every script in a <game>_cnv.bin against its source file: the same lines, none missing, none extra; the small
data files it holds byte for byte.
the packs hold the text decoded, so the source is decoded the same way first. exits 77 with no data.

usage: cnvpack_source_test.py DATA_DIR REPO

  -h, --help  this text
"""
import os
import struct
import sys
import zlib


# the small data files the pack holds byte for byte (formats/cnvpack.cpp's cnvPackRaw)
RAW = ('dta', 'seq', 'wzl', 'arr', 'loc', 'fld', 'fnt', 'ini', 'ine', 'bmp', 'inf', 'txt')
# the games whose pack holds the scripts as shipped (GameProfile::textLinesRisp: risp)
OWN_READER = ('risp',)


def entries(path):
    blob = open(path, 'rb').read()
    if blob[:4] != b'BCZ1':
        sys.exit('%s: not a script pack' % path)
    d = zlib.decompress(blob[20:], -15)
    n = struct.unpack('<I', d[:4])[0]
    at, out = 4, []
    for _ in range(n):
        size = struct.unpack('<I', d[at:at + 4])[0]
        name = d[at + 4:at + 4 + size].decode('latin-1')
        at += 4 + size
        out.append((name, *struct.unpack('<II', d[at:at + 8])))
        at += 8
    return [(name, d[at + o:at + o + s]) for name, o, s in out]


def main():
    if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
        print(__doc__.strip())
        return 0
    data, repo = sys.argv[1:3]
    sys.path.insert(0, os.path.join(repo, 'tools', 'winetrace'))
    from cnvcat import decode
    bad = checked = 0
    for line in open(os.path.join(repo, 'games.tsv')):
        c = line.rstrip('\n').split('\t')
        if line.startswith('#') or len(c) < 5:
            continue
        pack = os.path.join(data, c[3], c[3] + '_cnv.bin')
        src = os.path.join(repo, '..', c[4])
        if not os.path.exists(pack) or not os.path.isdir(src):
            continue
        scripts = {}
        for root, _, names in os.walk(src):
            for f in names:
                # (the packer leaves out ddraw.ini, a display wrapper's settings, and rikn's levdef.fld, which nothing opens)
                if f.rsplit('.', 1)[-1].lower() in ('cnv', 'def', 'class') + RAW and f.lower() not in ('ddraw.ini', 'levdef.fld', 'struktura_bazy.txt', 'readme.txt', 'licencja.txt'):
                    p = os.path.join(root, f)
                    scripts[os.path.relpath(p, src).lower()] = p
        for name, text in entries(pack):
            p = scripts.pop(name.lower(), None)
            if not p:
                print('%s: %s has no source' % (c[0], name))
                bad += 1
                continue
            checked += 1
            # risp's scripts are packed as shipped (its loader reads them through its own coder: assetpack's
            # packScripts), so they are compared byte for byte too
            if name.rsplit('.', 1)[-1].lower() in RAW or c[0] in OWN_READER:
                # the small data files: the very bytes
                if open(p, 'rb').read() != text:
                    print('%s: %s differs from %s' % (c[0], name, p))
                    bad += 1
                continue
            # (bdash.cnv is plain text with crlf: the game's line reader takes the cr off)
            source = decode(open(p, 'rb').read()).encode('latin-1').replace(b'\r\n', b'\n')
            if source.rstrip(b'\n') != text.rstrip(b'\n'):
                print('%s: %s differs from %s' % (c[0], name, p))
                bad += 1
        for k in scripts:
            print('%s: %s is not in the pack' % (c[0], k))
            bad += 1
        print('%s: %s' % (c[0], c[4]))
    if not checked:
        print('no packs or sources to compare')
        return 77
    print('%d scripts, %d problems' % (checked, bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
