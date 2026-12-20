#!/usr/bin/env python3
"""lists the paths changed since BASE that match tools/newton-paths.txt; exit 0 when there are any, 1 when none.

usage: newtonpaths.py BASE [HEAD]
"""
import fnmatch, os, subprocess, sys

if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
    print(__doc__.strip())
    sys.exit(0)
if len(sys.argv) < 2:
    print(__doc__.strip(), file=sys.stderr)
    sys.exit(2)
root = subprocess.check_output(['git', 'rev-parse', '--show-toplevel'], text=True).strip()
globs = [l.strip() for l in open(os.path.join(root, 'tools/newton-paths.txt'))
         if l.strip() and not l.lstrip().startswith('#')]
head = sys.argv[2] if len(sys.argv) > 2 else 'HEAD'
changed = subprocess.check_output(['git', '-C', root, 'diff', '--name-only', sys.argv[1], head], text=True).split()
hit = [p for p in changed if any(fnmatch.fnmatch(p, g) for g in globs)]
for p in hit:
    print(p)
sys.exit(0 if hit else 1)
