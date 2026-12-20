#!/usr/bin/env python3
"""the call sites of the variable pools' allocX in one dump of tools/ghidra/DumpNormalized.java, each
sorted by what follows the call, a register copy of the result followed: "sets" when it is first the
this of a setter (setValue of its type, or the vtable's +0xa0 copy), "read" when a method or an
instruction uses it first, "passed" when it is pushed for a call, "kept" when it is stored outside
the stack, "returned", "lost", "wrongtype" when the setter is another type's. only "sets" needs no reading by
hand.

usage: allocsites.py DUMP.txt OUT.tsv"""
import sys

ALLOC = {0x10001afa: 'int', 0x100023bf: 'string', 0x10005e93: 'bool', 0x10006c7b: 'double', 0x10003f12: 'copy'}
SETTERS = {0x10003ca6: 'int', 0x1000759a: 'string', 0x100026d0: 'bool', 0x10001505: 'double'}


def main():
    if len(sys.argv) != 3 or sys.argv[1] in ('-h', '--help'):
        print(__doc__)
        sys.exit(0 if len(sys.argv) > 1 and sys.argv[1] in ('-h', '--help') else 2)
    funcs, cur = [], None
    for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
        line = line.rstrip('\n')
        if line.startswith('F '):
            cur = (int(line.split()[1], 16), [])
            funcs.append(cur)
        elif line.startswith('E '):
            cur = None
        elif cur is not None:
            cur[1].append(line)
    out = open(sys.argv[2], 'w')
    out.write('function\tindex\ttype\tclass\tnext\n')
    counts = {}
    for entry, ins in funcs:
        for i, x in enumerate(ins):
            if not x.startswith('CALL @'):
                continue
            try:
                t = int(x[6:].split()[0], 16)
            except ValueError:
                continue
            if t not in ALLOC:
                continue
            held = {'EAX'}
            cls = 'read'
            pushed = False
            regs = ('EAX', 'EBX', 'ECX', 'EDX', 'ESI', 'EDI', 'EBP')
            for y in ins[i + 1:i + 40]:
                op, _, rest = y.partition(' ')
                parts = [p.strip() for p in rest.split('|')] if rest else []
                dst = parts[0] if parts else ''
                srcs = parts[1:] if op not in ('PUSH', 'CALL', 'TEST', 'CMP') else parts
                uses = any(any(r == w or w.startswith(r + ',') for r in held) for w in srcs)
                if op == 'MOV' and len(parts) == 2:
                    if parts[1] in held:
                        if dst in regs:
                            held.add(dst)
                            continue
                        if dst.startswith('ESP,') or dst.startswith('EBP,-'):
                            continue  # a local of its own
                        cls = 'kept'
                        break
                    if dst in held:
                        held.discard(dst)
                        if not held:
                            break
                        continue
                    if uses:
                        break
                    continue
                if op == 'PUSH':
                    if parts and parts[0] in held:
                        pushed = True
                    continue
                if op == 'CALL':
                    if 'ECX' in held:
                        c = parts[0] if parts else ''
                        tt = 0
                        if c.startswith('@'):
                            try:
                                tt = int(c[1:], 16)
                            except ValueError:
                                pass
                        # the setter has to be the pool's own type (SYSTEM^GETDATESTRING sets an int as a string)
                        if tt in SETTERS:
                            cls = 'sets' if SETTERS[tt] == ALLOC[t] else 'wrongtype'
                        elif '0xa0' in c:
                            cls = 'sets'
                        else:
                            cls = 'read'
                        break
                    if pushed:
                        cls = 'passed'
                        break
                    for r in ('EAX', 'ECX', 'EDX'):
                        held.discard(r)
                    if not held:
                        cls = 'lost'
                        break
                    continue
                if op == 'RET':
                    cls = 'returned' if 'EAX' in held else 'lost'
                    break
                if op in ('LEA',) and dst in held:
                    held.discard(dst)
                    continue
                if uses or (dst in held):
                    break
            key = (ALLOC[t], cls)
            counts[key] = counts.get(key, 0) + 1
            nxt = ' ; '.join(ins[i + 1:i + 5])
            out.write('%x\t%d\t%s\t%s\t%s\n' % (entry, i, ALLOC[t], cls, nxt[:200]))
    for k in sorted(counts):
        print(k[0], k[1], counts[k])


if __name__ == '__main__':
    main()
