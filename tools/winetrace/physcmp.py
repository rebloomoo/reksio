#!/usr/bin/env python3
"""compares the physics lines (phy cj slvi slvo) and the random draws of a run, tick by tick, the rewrite against
the original under wine. a run that ends early on either side is a failure, not a pass over the shorter one: both
must reach the last tick of the rewrite less MARGIN (the end of the run, where the sides stop at different lines).
a trace without any natural sound end over LONG ticks is also a failure: its sound device was not running.
an original trace with a "gatetimeout N" line (patch_dll.py's input gate ran out of waits) is invalid: its
replayed input reached the game on whatever pass the input thread next ran. a "vdsound" line (fast
mode's virtual DirectSound was asked a method it does not model, and held) is invalid too.

usage: physcmp.py RUNDIR [RUNDIR...]

  RUNDIR    holds RTYPE.dll and RTYPE.ours
  --margin N   ticks allowed at the end (default 2)
  -h, --help   this text

exit 0 when every run passes
"""
import sys

KEYS = ('phy', 'cj', 'slvi', 'slvo')
LONG = 1500


def read(path, pre):
    lines, rnd, t, wav, gate, vds = [], [], 0, 0, None, None
    for l in open(path, encoding='latin-1'):
        if l.startswith(pre):
            l = l[len(pre):]
        if l.startswith('tick'):
            t += 1
            continue
        k = l.split(' ', 1)[0]
        if k == 'gatetimeout' and gate is None:
            gate = t + 1
        if k == 'vdsound' and vds is None:
            vds = (t + 1, l.strip())
        if k == 'wavend' and 'TLOSTRONY' in l:
            wav += 1
        if k == 'rnd':
            rnd.append((t, l.split()[1].split('@')[0]))
        elif k in KEYS:
            p = [x.replace('80000000', '00000000') for x in l.split()]
            if k == 'phy':
                p[1] = 'b'
            if k == 'slvi':
                n = int(p[1], 16)
                for g in range(4):
                    for i in range(n, 6):
                        p[2 + g * 6 + i] = '-'
            if k == 'cj':
                p = p[:10]
                p[8] = '-'
            if k == 'slvo':
                p = p[:2 + int(p[1], 16)] if int(p[1], 16) < 6 else p[:8]
            lines.append((t, p))
    return lines, rnd, t, wav, gate, vds


def check(run, margin):
    a, ra, ta, wa, ga, va = read(run + '/RTYPE.dll', '')
    b, rb, tb, _, _, _ = read(run + '/RTYPE.ours', 'dll ')
    end = tb - margin
    bad = []
    # the line comes before the tick line of the pass whose input was late
    if ga is not None:
        bad.append(f'input gate timed out: invalid run (tick {ga})')
    if va is not None:
        bad.append(f'{va[1]}: invalid run (tick {va[0]})')
    # a run where either side traced nothing (wine did not start, the rewrite could not boot) is no match
    if not a or not b or tb <= 0:
        bad.append(f'empty trace: {len(a)} original lines, {len(b)} rewrite lines, rewrite through tick {tb}')
    if ta < end:
        bad.append(f'original ends at tick {ta}, rewrite at {tb}')
    if ta > LONG and wa == 0:
        bad.append('no natural sound end in the trace')
    ca = [x for x in a if x[0] <= end]
    cb = [x for x in b if x[0] <= end]
    for x, y in zip(ca, cb):
        if x != y:
            bad.append(f'lines differ at tick {x[0]} / {y[0]}: {x[1][0]}')
            break
    else:
        if len(ca) != len(cb):
            bad.append(f'{len(ca)} lines against {len(cb)} through tick {end}')
    da = [x for x in ra if x[0] <= end]
    db = [x for x in rb if x[0] <= end]
    if da != db:
        for x, y in zip(da, db):
            if x != y:
                bad.append(f'draws differ at tick {x[0]} / {y[0]}')
                break
        else:
            bad.append(f'{len(da)} draws against {len(db)} through tick {end}')
    return bad, len(ca), len(da), end


args = sys.argv[1:]
margin = 2
if '--margin' in args:
    i = args.index('--margin')
    margin = int(args[i + 1])
    del args[i:i + 2]
if not args or args[0] in ('-h', '--help'):
    print(__doc__)
    sys.exit(0 if args else 2)
fail = 0
for r in args:
    bad, n, d, end = check(r, margin)
    print(('FAIL ' if bad else 'pass ') + f'{r}: {n} lines, {d} draws, through tick {end}' + ('; ' + '; '.join(bad) if bad else ''))
    fail += bool(bad)
sys.exit(1 if fail else 0)
