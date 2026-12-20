#!/usr/bin/env python3
"""makes a game copy start in another scene: START's __INIT__ sets SGSCENENAME to the scene
instead of "CUTSCENKI" (START still sets up the globals first; RiKWA's START jumps with
BEHGOTOSCENE^RUN("CUTSCENKI") instead). for scene by scene trace diffs:
run_wine.sh and the rewrite (--data) both run that copy. never point it at the original folder.

usage: startat.py GAMECOPY SCENE [CODE]   (SCENE "CUTSCENKI" puts it back)
CODE goes in front of the SGSCENENAME^SET, e.g. what a slot's click in MENUSLOTY would have
set: 'SGSLOTNAME^SET(0);SGAMEDIFFICULTY^SET("NORMAL");GSAVE^DBLOAD();' 

  -h, --help  this text

example:
  tools/winetrace/startat.py ../copy/game DZUNGLA
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cnvcat import decode, off  # noqa: E402


def encode(lines, cycle):
    # CTextCoder::codeLine 0x10001703 (char + getOffset(key)), a "<E>" after each line and a
    # line break after every cycle lines, as the game's files are written
    out = bytearray(b'{<C:%d>}\r\n' % cycle)
    key = col = 0
    for l in lines:
        for ch in l.encode('latin-1'):
            out.append((ch + off(key)) & 0xff)
            key = 0 if key == cycle - 1 else key + 1
        out += b'<E>'
        col += 1
        if col == cycle:
            out += b'\r\n'
            col = 0
    out += b'\r\n'
    return bytes(out)


def main():
    if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
        print(__doc__.strip())
        sys.exit(0)
    game, scene = sys.argv[1], sys.argv[2].upper()
    prelude = sys.argv[3] if len(sys.argv) > 3 else ''
    parent = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..')
    if os.path.realpath(game) in [os.path.realpath(os.path.join(parent, n)) for n in ('RiKN-Patched', 'RiKwA-Patched')]:
        raise SystemExit('refusing to write into the original game folder')
    # each part as the folder spells it (Dane/Game/Przygoda/Start/Start.cnv on a disk that does not fold case)
    path = game
    for part in ('dane', 'game', 'przygoda', 'start', 'start.cnv'):
        names = os.listdir(path) if os.path.isdir(path) else []
        path = os.path.join(path, next((n for n in names if n.lower() == part), part))
    # always from the file as the game has it (kept once as start.cnv.orig), so an earlier
    # CODE goes away
    orig = path + '.orig'
    if not os.path.exists(orig):
        open(orig, 'wb').write(open(path, 'rb').read())
    data = open(orig, 'rb').read()
    first = data[:data.index(b'\n')]
    cycle = int(first[4:first.index(b'>')])
    lines = decode(data).split('\n')
    done = 0
    for i, l in enumerate(lines):
        if l.startswith('__INIT__:CODE='):
            head, sep, tail = l.partition('SGSCENENAME^SET("')
            if not sep:
                head, sep, tail = l.partition('BEHGOTOSCENE^RUN("')
            assert sep, 'no scene jump in START __INIT__'
            name, q, rest = tail.partition('"')
            lines[i] = head + prelude + sep + scene + q + rest
            done += 1
    assert done == 1
    open(path, 'wb').write(encode(lines, cycle))
    print('START goes to', scene)


if __name__ == '__main__':
    main()
