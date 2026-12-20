#!/usr/bin/env python3
"""no fused multiply-add in the arm64 code this build compiles: every static library under the build
folder (ours and the dependencies built here, webp, opus, vorbis 1.0) and the objects of our own
targets, never a system library. a dependency's loose objects are left out, the libraries hold
what is current of them (a source the build no longer compiles keeps its old object).
fmadd, fmsub, fnmadd, fnmsub and the vector fmla, fmls round once where the dlls' x87 and sse code
rounds twice; cmake builds everything with -ffp-contract=off, this checks it held.
exits 77 when the build is not arm64 or has no objects.

the one fused instruction allowed: llvm's own lowering of fmod(x, 2.0) (frintz, then fmadd with
-2.0), which is exact either way and not a contraction (msvcr80_powlog.h's rintOf has it)

usage: nofma_test.py BUILD_DIR [OBJDUMP]

  -h, --help  this text
"""
import os
import re
import subprocess
import sys

FUSED = re.compile(r'^\s*[0-9a-f]+:\s+(fmadd|fmsub|fnmadd|fnmsub|fmla|fmls)(\.\w+)?\s+(.*)$')
FUNC = re.compile(r'^[0-9a-f]+ <(.*)>:$')
INSN = re.compile(r'^\s*[0-9a-f]+:\s+(\S+)\s*(.*)$')


def fmod2(window, ops):
    """the fmadd of fmod(x, 2.0): fmadd d, t, c, x with t = frintz(...) and c = -2.0 just before"""
    if len(ops) != 4:
        return False
    t, c = ops[1], ops[2]
    rounded = any(m == 'frintz' and a.split(',')[0].strip() == t for m, a in window)
    minus2 = any(m == 'fmov' and a.replace(' ', '') == '%s,#-2.00000000' % c for m, a in window)
    return rounded and minus2


def scan(path, objdump):
    out = subprocess.run([objdump, '-d', '--no-show-raw-insn', path], capture_output=True, text=True)
    found = []
    func = '?'
    window = []
    for line in out.stdout.splitlines():
        m = FUNC.match(line)
        if m:
            func = m.group(1)
            window = []
            continue
        m = FUSED.match(line)
        if m:
            ops = [o.strip() for o in m.group(3).split(',')]
            if not (m.group(1) == 'fmadd' and fmod2(window, ops)):
                found.append((func, line.strip()))
        m = INSN.match(line)
        if m:
            window = (window + [(m.group(1), m.group(2))])[-6:]
    return found


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
        print(__doc__)
        return 0 if len(sys.argv) >= 2 else 2
    build = sys.argv[1]
    objdump = sys.argv[2] if len(sys.argv) > 2 else 'objdump'
    files = []
    for root, _, names in os.walk(build):
        deps = os.path.relpath(root, build).split(os.sep)[0] == '_deps'
        files += [os.path.join(root, n) for n in names
                  if n.endswith('.a') or (n.endswith('.o') and not deps)]
    files.sort()
    if not files:
        print('no objects under', build)
        return 77
    objs = [f for f in files if f.endswith('.o')] or files
    head = subprocess.run(['file', objs[0]], capture_output=True, text=True).stdout
    if 'arm64' not in head and 'aarch64' not in head:
        print('not an arm64 build:', head.strip())
        return 77
    bad = 0
    for f in files:
        for func, insn in scan(f, objdump):
            print('%s: %s: %s' % (os.path.relpath(f, build), func, insn))
            bad += 1
    print('%d objects and libraries, %d fused instructions' % (len(files), bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
