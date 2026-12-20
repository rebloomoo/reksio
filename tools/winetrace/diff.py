#!/usr/bin/env python3
"""diff a wine trace (run_wine.sh OUT) against the rewrite's BLOOMOO_DLLTRACE=1 stderr.

both are cut into scenes at the "scene NAME" lines; per scene the event lines (no ticks) are
aligned with difflib and the differing runs printed. "run OBJ^M" lines right after an "ent"
of the same call are dropped from the dll side: the dll calls by name only when the entry
has no method id (wine side by side).

usage: diff.py DLL.trace OURS.err [--scene NAME] [--context N] [--max N] [--skip REGEX] [--ticks N]
--ticks N compares only the first N passes of each (a virtual clock run: the same passes)
--runs keeps the "run OBJ^METHOD" lines (left out by default, see scenes())
--skip drops matching lines on both sides (e.g. "ONFRAMECHANGED" when the animation timing
of a real time run against a 60 Hz one is in the way)

--scene NAME only that scene; --context N lines of context (default 3); --max N differing runs
shown (default 40)
-h, --help this text

example:
  tools/winetrace/diff.py /tmp/d/DZUNGLA.dll /tmp/d/DZUNGLA.ours --ticks 1200 --max 30 --context 4
"""
import difflib
import re
import sys


SKIP = None
TICKS = None  # --ticks N: only the first N passes of each trace
RUNS = False  # --runs: compare the by-name "run" lines too


def load(path, ours):
    out = []
    ticks = 0
    for l in open(path, encoding='latin-1'):
        l = l.rstrip('\n')
        if ours:
            if not l.startswith('dll '):
                continue
            l = l[4:]
        if l == 'tick':
            ticks += 1
            if TICKS is not None and ticks > TICKS:
                break
        if l.startswith('wavend '):
            continue  # the original's sound ends, for BLOOMOO_SOUNDENDS only
        if l.startswith('rnd ') and '@' in l:
            l = l[:l.index('@')]  # the dll's line carries the caller of rand()
        if SKIP and SKIP.search(l):
            continue
        out.append(l)
    return out


def scenes(lines, dll):
    res = []  # (name, [lines], [pass of each line])
    cur = ('(boot)', [], [])
    pending = []  # methods of the last object call entries, for their by-name run lines
    tick = 0
    for l in lines:
        if l == 'tick':
            tick += 1
            continue
        if l.startswith('scene '):
            res.append(cur)
            cur = (l[6:], [], [])
            continue
        if l.startswith('run ') and not RUNS:
            # the dll prints one for an entry without a method id (the rewrite cannot tell
            # which have one) and for every GROUP member; whatever a call does shows in the
            # lines after it, so by default they are left out on both sides
            continue
        if l.startswith('run '):
            # an entry without a method id calls by name after its arguments ran: the run line
            # carries the resolved object (a *deref or $n target, the entry keeps the variable's
            # name), so match on the method. the rewrite prints no such line, but it prints the
            # by-name runs of a GROUP's members as the dll does, and the first of those can be
            # taken for one: the same rule on both sides
            m = l[4:].rsplit('^', 1)[-1]
            if m in pending:
                pending.remove(m)
                continue
        if l.startswith('ent ') and (len(l) > 160 or l.endswith('...')):
            # wine's debugstr cuts long lines (they end in "..."): compare a fixed prefix of
            # both sides
            l = l[:160] + '...'
        if l.startswith('ent '):
            t = l.split('|')
            if len(t) >= 3 and t[-1]:
                pending.append(t[-1])
                del pending[:-8]
        cur[1].append(l)
        cur[2].append(tick)
    res.append(cur)
    return res


def opcodes(a, b):
    """the differing runs as (tag, i1, i2, j1, j2); difflib for small scenes, the system diff
    (Myers, fast on the long ones) otherwise"""
    if len(a) + len(b) < 8000:
        sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
        return [op for op in sm.get_opcodes() if op[0] != 'equal']
    import subprocess
    import tempfile
    with tempfile.TemporaryDirectory() as t:
        pa, pb = t + '/a', t + '/b'
        open(pa, 'w', encoding='latin-1').write('\n'.join(a) + '\n')
        open(pb, 'w', encoding='latin-1').write('\n'.join(b) + '\n')
        out = subprocess.run(['diff', pa, pb], capture_output=True, text=True, encoding='latin-1').stdout
    ops = []
    for l in out.split('\n'):
        m = re.match(r'^(\d+)(?:,(\d+))?([acd])(\d+)(?:,(\d+))?$', l)
        if not m:
            continue
        a1, a2, c, b1, b2 = m.groups()
        a1, b1 = int(a1), int(b1)
        a2 = int(a2) if a2 else a1
        b2 = int(b2) if b2 else b1
        if c == 'a':
            ops.append(('insert', a1, a1, b1 - 1, b2))
        elif c == 'd':
            ops.append(('delete', a1 - 1, a2, b1, b1))
        else:
            ops.append(('replace', a1 - 1, a2, b1 - 1, b2))
    return ops


def main():
    if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
        print(__doc__.strip())
        sys.exit(0)
    a = sys.argv[1:]
    only = None
    ctx = 3
    mx = 40
    if '--scene' in a:
        i = a.index('--scene'); only = a[i + 1]; del a[i:i + 2]
    if '--context' in a:
        i = a.index('--context'); ctx = int(a[i + 1]); del a[i:i + 2]
    if '--skip' in a:
        global SKIP
        i = a.index('--skip'); SKIP = re.compile(a[i + 1]); del a[i:i + 2]
    if '--ticks' in a:
        global TICKS
        i = a.index('--ticks'); TICKS = int(a[i + 1]); del a[i:i + 2]
    if '--runs' in a:
        global RUNS
        RUNS = True
        a.remove('--runs')
    if '--max' in a:
        i = a.index('--max'); mx = int(a[i + 1]); del a[i:i + 2]
    d = scenes(load(a[0], False), True)
    o = scenes(load(a[1], True), False)
    print('dll scenes: ', ' '.join(n for n, _, _ in d))
    print('ours scenes:', ' '.join(n for n, _, _ in o))
    # pair scenes in order of appearance by name
    used = set()
    for k, (name, dl, dp) in enumerate(d):
        if only and name != only:
            continue
        j = next((j for j, (n, _, _) in enumerate(o) if n == name and j not in used), None)
        if j is None:
            print('== %s: not reached here' % name)
            continue
        used.add(j)
        ol, op = o[j][1], o[j][2]
        # a scene both left is compared whole; the one a trace stopped in only as far as the
        # shorter one goes
        last = k == len(d) - 1 or j == len(o) - 1
        n = min(len(dl), len(ol)) if last else max(len(dl), len(ol))
        ops = opcodes(dl[:n], ol[:n])
        print('== %s: dll %d lines, ours %d, compared %d, %d differing runs' % (name, len(dl), len(ol), n, len(ops)))
        # one side stopped: the rest of the other is not compared, which is no pass
        if len(dl) != len(ol) and abs(len(dl) - len(ol)) > max(len(dl), len(ol)) // 100:
            print('   SHORT: %d lines of one side were not compared' % abs(len(dl) - len(ol)))
        for tag, i1, i2, j1, j2 in ops[:mx]:
            # the pass (tick count) each side was in
            pa = dp[min(i1, len(dp) - 1)] if dp else 0
            pb = op[min(j1, len(op) - 1)] if op else 0
            print('  @%d/%d %s (pass %d/%d)' % (i1, j1, tag, pa, pb))
            for l in dl[max(0, i1 - ctx):i1]:
                print('     ' + l)
            for l in dl[i1:i2]:
                print('   - ' + l)
            for l in ol[j1:j2]:
                print('   + ' + l)


if __name__ == '__main__':
    main()
