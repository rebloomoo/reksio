#!/usr/bin/env python3
"""compares pictures, which the script traces do not: a timer added to a copy of a scene's cnv saves
the screen through CANVASOBSERVER^SAVE, both sides run the copy through scenediff.sh (same clock,
seed, input, sound ends) and the dumps are compared pixel by pixel. one run at a time, wine alone.

usage: pixeldiff.py GAMECOPY OUTDIR SCENE SECONDS [options]

GAMECOPY  a writable copy of the game folder, made by this tool's caller (cp -cR). never the original
SCENE     the scene name, as scenediff.sh takes it
SECONDS   the longest run in game seconds; a chain ends earlier, on GAME^EXIT

  --cnv REL       the scene's cnv under dane/game/przygoda (default SCENE/SCENE.cnv, lower case)
  --elapse MS     time between dumps on the 60 Hz clock (default 500)
  --events E      as scenediff.sh's EVENTS
  --prelude CODE  as scenediff.sh's WINETRACE_PRELUDE
  --chain A,B,C   CUTSCENKI only: play these subscenes one after the other and exit, the dumps
                  named after them. the first is entered with GAME_STATUS changed
  --wavcap S      cuts every wav of the copy's wavs folder to S seconds, so that a script's
                  waits on speech pass faster: every step of the script is still reached, for
                  less time than in the game. off by default
  --keep          keeps dumps that are the same
  -h, --help      this text

writes OUTDIR/SCENE.dll, .ours, .diff (scenediff.sh), OUTDIR/differ/*.png (original, ours, side by
side, for the screens that differ) and prints a line per dump prefix: screens, same, distinct screens,
pixels off, the first dump that differs and its box, then how far the original's trace got: passes,
scenes, and which objects raised signals. without --chain the dumps stop when the scene is left, and
go on, numbered on, when it is entered again.

example:
  tools/winetrace/pixeldiff.py ../copy/game /tmp/px CUTSCENKI 600 --chain 00B_INTRO --elapse 250
"""
import argparse
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import wave
import zlib

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
from cnvcat import decode  # noqa: E402
from startat import encode  # noqa: E402


def counter():
    return ['', 'OBJECT=TPXN', 'TPXN:TYPE=INTEGER', 'TPXN:VALUE=0', '']


def timer(elapse, name):
    return ['OBJECT=TPX', 'TPX:TYPE=TIMER', 'TPX:ENABLED=TRUE', f'TPX:ELAPSE={elapse}', 'TPX:TICKS=0',
            'TPX:ONTICK={TPXN^INC();CANVASOBSERVER^SAVE(["$F"+%s+"_"+TPXN+".IMG"]);}' % name, '']


def read_cnv(path):
    # always from the file as the game has it (kept once as .orig), so an earlier run goes away
    orig = path + '.orig'
    if not os.path.exists(orig):
        shutil.copyfile(path, orig)
    data = open(orig, 'rb').read()
    first = data[:data.index(b'\n')]
    # RiKWA's Bdash.cnv is plain text, without the {<C:n>} line: cycle 0
    cycle = int(first[4:first.index(b'>')]) if first.startswith(b'{<') else 0
    return decode(data).split('\n'), cycle


def write_cnv(path, lines, cycle):
    if cycle:
        open(path, 'wb').write(encode(lines, cycle))
    else:
        open(path, 'wb').write('\r\n'.join(l.rstrip('\r') for l in lines).encode('latin-1') + b'\r\n')


def patch_episode(path):
    # the counter lives in the episode: a scene that goes to itself gets its timer anew, and
    # with a counter of its own the dumps of each entry would overwrite the last entry's
    lines, cycle = read_cnv(path)
    write_cnv(path, lines + counter(), cycle)


def patch_cnv(path, elapse, chain):
    lines, cycle = read_cnv(path)
    if chain:
        nexts = dict(zip(chain, chain[1:]))
        for i, l in enumerate(lines):
            m = re.match(r'SFINISHEDSCENE:ONCHANGED\^(\w+)=', l)
            if m:
                n = nexts.get(m[1])
                code = f'GSAVE^SET("CS_SCENE_NAME","{n}");PRZYGODA^GOTO("CUTSCENKI");' if n else 'GAME^EXIT();'
                lines[i] = f'{m[0]}{{{code}}}'
    # a scene's name is in the dump's name only in a chain, where one run has many
    lines += (counter() if chain else []) + timer(elapse, 'SPATHNAME' if chain else '"S"')
    write_cnv(path, lines, cycle)


def cap_wavs(game, secs):
    for p in glob.glob(os.path.join(game, 'wavs', '**', '*'), recursive=True):
        try:
            with wave.open(p) as w:
                par, n = w.getparams(), int(w.getframerate() * secs)
                if w.getnframes() <= n:
                    continue
                frames = w.readframes(n)
        except (wave.Error, EOFError, IsADirectoryError):
            continue
        with wave.open(p, 'wb') as w:
            w.setparams(par)
            w.writeframes(frames)


def dumps(d):
    # the rewrite's vfs writes lower case names
    return glob.glob(os.path.join(d, 'F*_*.IMG')) + glob.glob(os.path.join(d, 'f*_*.img'))


def read_img(p):
    d = open(p, 'rb').read()
    _, w, h, depth, size = struct.unpack('<5I', d[:20])
    return w, h, d[40:40 + size]


def png(path, w, h, rgb):
    def chunk(t, b):
        return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    raw = b''.join(b'\0' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(raw, 1)) + chunk(b'IEND', b''))


def to_rgb(px):
    out = bytearray(len(px) // 2 * 3)
    for i in range(len(px) // 2):
        v = px[2 * i] | px[2 * i + 1] << 8
        out[3 * i] = (v >> 11) * 255 // 31
        out[3 * i + 1] = (v >> 5 & 63) * 255 // 63
        out[3 * i + 2] = (v & 31) * 255 // 31
    return bytes(out)


def side_by_side(path, w, h, a, b):
    ra, rb = to_rgb(a), to_rgb(b)
    rows = bytearray()
    for y in range(h):
        rows += ra[y * w * 3:(y + 1) * w * 3] + rb[y * w * 3:(y + 1) * w * 3]
    png(path, 2 * w, h, bytes(rows))


def bbox(a, b, w):
    xs, ys = [], []
    for i in range(0, len(a), 2):
        if a[i:i + 2] != b[i:i + 2]:
            xs.append(i // 2 % w)
            ys.append(i // 2 // w)
    return min(xs), min(ys), max(xs), max(ys)


def reach(trace, frames):
    # what the original's trace saw in the passes compared: passes, scenes, the signals of the game's
    # own objects (not the dump timer's, not the mouse's) as a measure of how far the input got
    ticks, scenes, sigs = 0, [], {}
    try:
        lines = open(trace, encoding='latin-1')
    except OSError:
        return ticks, scenes, sigs
    for l in lines:
        q = l.split()
        if not q:
            continue
        if q[0] == 'tick':
            ticks += 1
            if ticks > frames:
                break
        elif q[0] == 'scene' and len(q) > 1:
            scenes.append(q[1])
        elif q[0] == 'sig' and len(q) > 1 and not q[1].startswith(('TPX', 'MOUSE')):
            sigs[q[1]] = sigs.get(q[1], 0) + 1
    return ticks, scenes, sigs


def compare(out, keep, scene, elapse, secs, full=False):
    # a dump's name is F<prefix>_<n>.IMG
    groups = {}
    shown = {}
    wine, ours = os.path.join(out, 'wine'), os.path.join(out, 'ours')
    os.makedirs(os.path.join(out, 'differ'), exist_ok=True)
    nw, no = set(os.listdir(wine)), set(os.listdir(ours))
    names = nw & no
    # in the order they were made, not by name
    for n in sorted(names, key=lambda n: (n[:n.rindex('_')], int(n[n.rindex('_') + 1:-4]))):
        pre = n[1:n.rindex('_')]
        num = int(n[n.rindex('_') + 1:-4])
        g = groups.setdefault(pre, dict(screens=0, same=0, off=0, worst=0, first=None, last=0, seen=set(), box=None))
        a, b = os.path.join(wine, n), os.path.join(ours, n)
        w, h, pa = read_img(a)
        w2, h2, pb = read_img(b)
        g['screens'] += 1
        g['last'] = num
        g['seen'].add(zlib.crc32(pa))
        off = -1 if (w, h) != (w2, h2) else sum(pa[i:i + 2] != pb[i:i + 2] for i in range(0, len(pa), 2)) if pa != pb else 0
        if off == 0:
            g['same'] += 1
        else:
            g['off'] += max(off, 0)
            g['worst'] = max(g['worst'], off)
            if g['first'] is None:
                g['first'] = num
                g['box'] = bbox(pa, pb, w) if off > 0 else 'size'
            # a few for a scene are enough to look at
            if shown.get(pre, 0) < 6 and off > 0:
                side_by_side(os.path.join(out, 'differ', n[:-4] + '.png'), w, h, pa, pb)
                shown[pre] = shown.get(pre, 0) + 1
        if not keep and off == 0:
            os.remove(a)
            os.remove(b)
    for pre, g in groups.items():
        # a dump is made on the pass the timer's elapse ends, on a 60 Hz clock
        print(f"{pre}: screens {g['screens']} same {g['same']} distinct {len(g['seen'])} pixels off {g['off']} worst {g['worst']}"
              f" first differing {g['first']} (pass ~{(g['first'] or 0) * elapse * 60 // 1000}) box {g['box']}"
              f" last dump {g['last']} (pass ~{g['last'] * elapse * 60 // 1000})")
    print(f'dumps wine {len(nw)} ours {len(no)} common {len(names)}')
    # a run that stopped early compared only that far: not a pass (two dumps either way is where the run ends)
    ticks, scenes, sigs = reach(os.path.join(out, scene + '.dll'), secs * 60)
    # the original runs a second past the rewrite's last pass, so it may have more when it got there
    if len(nw) + 2 < len(no) or (len(no) + 2 < len(nw) and ticks < secs * 60):
        print(f'SHORT: wine {len(nw)} dumps, ours {len(no)}: only the first {len(names)} compared')
    top = sorted(sigs.items(), key=lambda kv: -kv[1])[:6]
    print(f'wine passes in range {ticks} scenes {scenes} objects signalling {len(sigs)} top {top}')
    # a game that exits by itself ends early too: the trace's last lines say which
    if full and ticks < secs * 60:
        print(f'SHORT: wine ran {ticks} passes of {secs * 60}')
    # the sounds go on in real time: this count against another run of the same scene shows a run whose
    # sounds stalled
    try:
        ends = sum(1 for l in open(os.path.join(out, scene + '.dll'), encoding='latin-1') if l.startswith('wavend '))
    except OSError:
        ends = 0
    print(f'wine sound ends {ends}')


def main():
    ap = argparse.ArgumentParser(add_help=False)
    for a in ('game', 'out', 'scene'):
        ap.add_argument(a)
    ap.add_argument('secs', type=int)
    ap.add_argument('--cnv')
    ap.add_argument('--elapse', type=int, default=500)
    ap.add_argument('--events', default='')
    ap.add_argument('--prelude', default='')
    ap.add_argument('--chain', default='')
    ap.add_argument('--wavcap', type=float)
    ap.add_argument('--keep', action='store_true')
    if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
        print(__doc__.strip())
        return
    o = ap.parse_args()
    if os.path.realpath(o.game).rstrip('/').split('/')[-1] in ('RiKN-Patched', 'RiKwA-Patched', 'RiKN-Original', 'RiKwA-Original'):
        raise SystemExit('refusing to write into the original game folder')
    chain = [c for c in o.chain.split(',') if c]
    rel = o.cnv or f'{o.scene.lower()}/{o.scene.lower()}.cnv'
    # the scenes an earlier run patched go back, or a run going through them would dump there too
    for f in glob.glob(os.path.join(o.game, 'dane', 'game', 'przygoda', '**', '*.orig'), recursive=True):
        shutil.copyfile(f, f[:-5])
    patch_cnv(os.path.join(o.game, 'dane', 'game', 'przygoda', rel), o.elapse, chain)
    if not chain:
        patch_episode(os.path.join(o.game, 'dane', 'game', 'przygoda', 'przygoda.cnv'))
    if o.wavcap:
        cap_wavs(o.game, o.wavcap)
    prelude = o.prelude
    if chain:
        prelude += f'SGSLOTNAME^SET(0);SGAMEDIFFICULTY^SET("NORMAL");GSAVE^DBLOAD();GSAVE^GSET("GAME_STATUS","CHAIN");GSAVE^SET("CS_SCENE_NAME","{chain[0]}");'
    wine, ours = os.path.join(o.out, 'wine'), os.path.join(o.out, 'ours')
    for d in (wine, ours):
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
    for f in dumps(o.game):
        os.remove(f)
    # each side's dumps out of the game folder as it ends
    # the original stops once it has made the run's passes, not after all of its slow time. by the dump's
    # number it stopped early or late in a scene entered again, whose timer starts anew. the time is
    # only a limit: a level that traces much runs at 8 passes a second under load
    passes = o.secs * 60 + 60
    env = dict(os.environ, WINETRACE_PRELUDE=prelude, WINETRACE_ENDPASSES='' if chain else str(passes),
               WINETRACE_SLOWDOWN=os.environ.get('WINETRACE_SLOWDOWN', '3' if chain else '20'),
               WINETRACE_AFTERWINE=f'mv "{o.game}"/F*_*.IMG "{wine}"/ 2>/dev/null || true')
    subprocess.run(['bash', os.path.join(here, 'scenediff.sh'), o.game, o.out, o.scene, str(o.secs), o.events], env=env)
    save = os.path.join(o.out, f'save-{o.scene}')
    for f in dumps(o.game) + dumps(save):
        shutil.move(f, os.path.join(ours, os.path.basename(f).lower()))
    for f in os.listdir(wine):
        os.rename(os.path.join(wine, f), os.path.join(wine, f.lower()))
    compare(o.out, o.keep, o.scene, o.elapse, o.secs, not chain)


if __name__ == '__main__':
    main()
