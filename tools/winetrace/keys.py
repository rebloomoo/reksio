#!/usr/bin/env python3
"""prints an --events string of keys for scene by scene diffs: from frame START on, a fixed pseudo
random walk of held keys, the same string for both runs. every EVERY frames at most one of KEYS
goes down for 1 to HOLD frames; keys in FIRE go down and up within 6 frames, many at a time.

usage: keys.py [START] [EVERY] [COUNT] [SEED] [KEYS] [HOLD] [FIRE]

KEYS and FIRE are comma separated DIK codes. defaults: 400 40 80 1 200,208,203,205 60 44
(the four arrows, and Z every time)

  -h, --help  this text

example:
  tools/winetrace/keys.py 400 40 80 1
"""
import sys

if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
    print(__doc__.strip())
    sys.exit(0)
a = sys.argv[1:] + [None] * 7
start = int(a[0] or 400)
every = int(a[1] or 40)
count = int(a[2] or 80)
s = int(a[3] or 1)
keys = [int(k) for k in (a[4] or '200,208,203,205').split(',') if k]
hold = int(a[5] or 60)
fire = [int(k) for k in (a[6] if a[6] is not None else '44').split(',') if k]
ev = []


def rnd(n):
    global s
    s = (s * 1103515245 + 12345) & 0x7fffffff
    return (s >> 8) % n


for k in range(count):
    f = start + k * every
    if keys:
        c = keys[rnd(len(keys))]
        ev.append((f, 'key', c))
        ev.append((f + 1 + rnd(hold), 'keyup', c))
    for c in fire:
        ev.append((f + 3, 'key', c))
        ev.append((f + 8, 'keyup', c))
# one key's up may fall past its next down: the order is by frame, downs after ups
ev.sort(key=lambda e: (e[0], e[1] != 'keyup'))
print(';'.join('%d:%s:%d' % e for e in ev))
