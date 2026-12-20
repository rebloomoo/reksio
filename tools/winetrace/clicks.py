#!/usr/bin/env python3
"""prints an --events string of clicks for scene by scene diffs: from frame START on, every
EVERY frames a move to the next point of a fixed pseudo random walk over the 800x600 screen,
then a press and a release a few frames later. the same string goes to both runs.

usage: clicks.py [START] [EVERY] [COUNT] [SEED]

  -h, --help  this text

defaults: START 300, EVERY 120, COUNT 15, SEED 1

example:
  tools/winetrace/clicks.py 300 120 15 1
"""
import sys

if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
    print(__doc__.strip())
    sys.exit(0)

start = int(sys.argv[1]) if len(sys.argv) > 1 else 300
every = int(sys.argv[2]) if len(sys.argv) > 2 else 120
count = int(sys.argv[3]) if len(sys.argv) > 3 else 15
seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1
ev = []
s = seed
for k in range(count):
    s = (s * 1103515245 + 12345) & 0x7fffffff
    x = 40 + (s >> 8) % 720
    s = (s * 1103515245 + 12345) & 0x7fffffff
    y = 40 + (s >> 8) % 480
    f = start + k * every
    ev += ['%d:move:%d,%d' % (f, x, y), '%d:down' % (f + 10), '%d:up' % (f + 16)]
print(';'.join(ev))
