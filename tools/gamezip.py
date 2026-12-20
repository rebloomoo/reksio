#!/usr/bin/env python3
# a zip of a game's folder for the checks of a game zip (src/platform/isofs.h reads it as a disc): the folder's files,
# under one folder of their own (--top NAME) or at the zip's top, the small ones deflated and the big ones stored (both
# ways read), and a mac's __MACOSX/ litter beside them. the folder is only read; give it a copy of the game's data
#   python3 -I tools/gamezip.py SRC OUT.zip [--top NAME] [--deflate-under BYTES]
import os
import sys
import zipfile


def main(argv):
    if len(argv) < 2 or '-h' in argv or '--help' in argv:
        print('usage: python3 -I tools/gamezip.py SRC OUT.zip [--top NAME] [--deflate-under BYTES]')
        return 0 if ('-h' in argv or '--help' in argv) else 2
    src, out = argv[0], argv[1]
    top, under = '', 1 << 20
    rest = argv[2:]
    while rest:
        if rest[0] == '--top' and len(rest) > 1:
            top = rest[1].strip('/') + '/'
            rest = rest[2:]
        elif rest[0] == '--deflate-under' and len(rest) > 1:
            under = int(rest[1])
            rest = rest[2:]
        else:
            print('unknown argument: ' + rest[0], file=sys.stderr)
            return 2
    n = 0
    with zipfile.ZipFile(out + '.part', 'w', allowZip64=True) as z:
        if top:
            z.writestr(zipfile.ZipInfo(top), b'')
        for dirpath, dirs, files in os.walk(src):
            dirs.sort()
            for f in sorted(files):
                p = os.path.join(dirpath, f)
                rel = os.path.relpath(p, src).replace(os.sep, '/')
                small = os.path.getsize(p) < under
                z.write(p, top + rel, compress_type=zipfile.ZIP_DEFLATED if small else zipfile.ZIP_STORED, compresslevel=1 if small else None)
                n += 1
        z.writestr('__MACOSX/' + top + '._litter', b'\x00\x05\x16\x07')
    os.replace(out + '.part', out)
    print('%s: %d files%s' % (out, n, ' under ' + top if top else ''))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
