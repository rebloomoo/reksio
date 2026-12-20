#!/usr/bin/env python3
"""pairs the functions of two dumps of tools/ghidra/DumpNormalized.java (N and W) and says which are the
same code: the same instructions, operands and lengths, every address mapped through pairs (a call
target through the function pairs, data through a data map that has to hold for every function, a
jump inside the function by its offset from the entry). pairs start from the exports of the same
name and grow through the calls of every pair found the same.

usage: dllpair.py N.txt W.txt OUT.tsv [PAIRS]
PAIRS: lines "N W" (hex bodies, a coverage table's) compared too.
OUT.tsv: N body, W body, same / differs (with the first differing line) / unpaired, export names"""
import sys
from collections import defaultdict, deque


def load(path):
    funcs, exports, order = {}, defaultdict(list), []
    cur = None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.rstrip('\n')
            if line.startswith('F '):
                _, entry, name, thunk = line.split(' ', 3)
                # a thunk of an import ("EXTERNAL:...") is a function of its own: its jump through the
                # import table pairs like any data
                ext = thunk == '-' or not all(c in '0123456789abcdef' for c in thunk)
                cur = {'entry': int(entry, 16), 'name': name, 'thunk': None if ext else int(thunk, 16), 'ins': []}
                funcs[cur['entry']] = cur
                order.append(cur['entry'])
            elif line.startswith('E '):
                _, name, at = line.split(' ', 2)
                exports[name].append(int(at, 16))
                cur = None
            elif cur is not None:
                cur['ins'].append(line)
    return funcs, exports, order


def body(funcs, a, seen=None):
    # thunks and incremental-link jumps to the function they lead to
    seen = seen or set()
    while a in funcs and a not in seen:
        seen.add(a)
        f = funcs[a]
        if f['thunk'] is not None:
            a = f['thunk']
            continue
        if len(f['ins']) == 1 and f['ins'][0].startswith('JMP @'):
            t = int(f['ins'][0][5:].split()[0], 16)
            if t in funcs:
                a = t
                continue
        break
    return a


def extent(funcs, order):
    # a function's address range, to the next function's entry
    ends = {}
    for i, a in enumerate(order):
        ends[a] = order[i + 1] if i + 1 < len(order) else a + 0x100000
    return ends


def main():
    if len(sys.argv) not in (4, 5) or sys.argv[1] in ('-h', '--help'):
        print(__doc__)
        sys.exit(0 if len(sys.argv) > 1 and sys.argv[1] in ('-h', '--help') else 2)
    nf, nx, norder = load(sys.argv[1])
    wf, wx, worder = load(sys.argv[2])
    nend, wend = extent(nf, norder), extent(wf, worder)
    # identical code folding (one body for several functions) differs between the two builds, so one
    # function can pair with several: every pair is compared on its own
    seen = set()
    callsof = {}
    dmap, rdmap = {}, {}
    result = {}
    names = defaultdict(set)
    work = deque()

    def offer(a, b):
        if (a, b) not in seen:
            seen.add((a, b))
            work.append((a, b))
        return True

    for name, ats in nx.items():
        if name in wx and len(ats) == 1 and len(wx[name]) == 1:
            a, b = body(nf, ats[0]), body(wf, wx[name][0])
            if a in nf and b in wf:
                names[a].add(name)
                offer(a, b)

    if len(sys.argv) == 5:
        for line in open(sys.argv[4]):
            p = line.split()
            if len(p) == 2:
                a, b = body(nf, int(p[0], 16)), body(wf, int(p[1], 16))
                if a in nf and b in wf:
                    offer(a, b)

    # the ones no export reaches: a shape (the instructions with every address left out) that only one
    # function has in each dll pairs them, then they are compared like any other
    def shape(f):
        return tuple(' '.join('@' if t.startswith('@') else t for t in x.split(' ')) for x in f['ins'])
    ns, ws = defaultdict(list), defaultdict(list)
    for a, f in nf.items():
        if f['thunk'] is None and body(nf, a) == a and f['ins']:
            ns[shape(f)].append(a)
    for b, f in wf.items():
        if f['thunk'] is None and body(wf, b) == b and f['ins']:
            ws[shape(f)].append(b)
    for k, la in ns.items():
        lb = ws.get(k)
        if len(la) == 1 and lb and len(lb) == 1 and len(k) >= 4:
            offer(la[0], lb[0])

    def compare(a, b):
        fa, fb = nf[a], wf[b]
        if len(fa['ins']) != len(fb['ins']):
            return 'length %d / %d' % (len(fa['ins']), len(fb['ins'])), []
        calls, dpairs = [], []
        for i, (x, y) in enumerate(zip(fa['ins'], fb['ins'])):
            tx, ty = x.split(' '), y.split(' ')
            if len(tx) != len(ty):
                return 'line %d: %s / %s' % (i, x, y), []
            for u, v in zip(tx, ty):
                if u == v and not u.startswith('@'):
                    continue
                if not (u.startswith('@') and v.startswith('@')):
                    return 'line %d: %s / %s' % (i, x, y), []
                try:
                    p, q = int(u[1:].rstrip(','), 16), int(v[1:].rstrip(','), 16)
                except ValueError:
                    return 'line %d: %s / %s' % (i, x, y), []
                inside_a, inside_b = a <= p < nend[a], b <= q < wend[b]
                if inside_a or inside_b:
                    if not (inside_a and inside_b and p - a == q - b):
                        return 'line %d: %s / %s' % (i, x, y), []
                elif p in nf and q in wf:
                    calls.append((body(nf, p), body(wf, q)))
                else:
                    dpairs.append((p, q))
        return None, (calls, dpairs)

    while work:
        a, b = work.popleft()
        why, got = compare(a, b)
        if why:
            result[(a, b)] = ('differs', why)
            continue
        calls, dpairs = got
        bad = None
        for c, d in calls:
            if not offer(c, d):
                bad = 'call pairs with another: %x / %x' % (c, d)
                break
        if not bad:
            for p, q in dpairs:
                if dmap.get(p, q) != q or rdmap.get(q, p) != p:
                    bad = 'data maps elsewhere: %x / %x' % (p, q)
                    break
            if not bad:
                for p, q in dpairs:
                    dmap[p], rdmap[q] = q, p
        result[(a, b)] = ('differs' if bad else 'same', bad or '')
        callsof[(a, b)] = calls

    # the same all the way down: a pair whose own code is the same but that calls a pair that differs
    # (another function, or one that changed) differs too
    changed = True
    while changed:
        changed = False
        for k, (st, why) in list(result.items()):
            if st != 'same':
                continue
            for c in callsof.get(k, []):
                if result.get(c, ('differs',))[0] != 'same':
                    result[k] = ('differs', 'calls %x / %x, which differ' % c)
                    changed = True
                    break
    byn = defaultdict(list)
    for (a, b), v in result.items():
        byn[a].append((b, v))
    with open(sys.argv[3], 'w') as out:
        out.write('n\tw\tstatus\twhy\tnames\n')
        for a in norder:
            f = nf[a]
            if f['thunk'] is not None or body(nf, a) != a:
                continue
            for b, (st, why) in sorted(byn.get(a, [])):
                out.write('%x\t%x\t%s\t%s\t%s\n' % (a, b, st, why, ','.join(sorted(names[a]))[:300]))
            if a not in byn:
                out.write('%x\t-\tunpaired\t\t%s\n' % (a, ','.join(sorted(names[a]))[:300]))
    st = defaultdict(int)
    for v in result.values():
        st[v[0]] += 1
    print('pairs', len(result), 'same', st['same'], 'differs', st['differs'],
          'N functions paired', len(byn), 'unpaired N', sum(1 for a in norder if nf[a]['thunk'] is None and body(nf, a) == a and a not in byn))


if __name__ == '__main__':
    main()
