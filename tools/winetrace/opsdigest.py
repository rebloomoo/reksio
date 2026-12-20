#!/usr/bin/env python3
"""digests of the phy lines of a trace (with BLOOMOO_TRACEPHYS's fields, from the original under wine with
a probe at Newton 0x10010ae0: ecx ecx+30x2 ecx+50x2 ecx+70x2 ecx+40x4 ecx+60x3 ecx+88 ecx+0x1), the same
World::digest counts, up to the lines of the rewrite's trace and every N of them, for tests/newton_replay.h.

usage: opsdigest.py WINE_TRACE OURS_TRACE EVERY > out.digest

  -h, --help  this text
"""
import sys

if len(sys.argv) != 4:
    print(__doc__)
    sys.exit(0 if len(sys.argv) > 1 and sys.argv[1] in ('-h', '--help') else 2)


def rows(path):
    for line in open(path, encoding='latin-1'):
        if line.startswith('phy '):
            yield line.split()[2:17]


limit = sum(1 for _ in rows(sys.argv[2]))
every = int(sys.argv[3])
d = 0xcbf29ce484222325
n = 0
last = None
for r in rows(sys.argv[1]):
    if n >= limit:
        break
    for x in r:
        u = int(x, 16)
        if u == 0x80000000:
            u = 0
        d = ((d ^ u) * 0x100000001b3) & 0xffffffffffffffff
    n += 1
    if n % every == 0 or n == limit:
        print(n, '%016x' % d)
