#!/usr/bin/env python3
"""the trace lines out of wine's +debugstr output: every OutputDebugStringA "..." with wine's
escapes undone (debugstr_a: \\\\ \\" \\n \\r \\t and \\xNN for bytes outside printable ascii,
e.g. a frame named "BEZ TYTU\\xa3U.BMP"), latin-1 like the rewrite's trace; a line wine cut
short keeps its "...".

usage: debugstr.py RAW OUT

  -h, --help  this text

example:
  tools/winetrace/debugstr.py run.trace.raw run.trace
"""
import re
import sys

ESC = re.compile(r'\\(x[0-9a-fA-F]{2}|[\\"nrt0])')
MAP = {'\\': '\\', '"': '"', 'n': '\n', 'r': '\r', 't': '\t', '0': '\0'}


def unescape(s):
    return ESC.sub(lambda m: chr(int(m.group(1)[1:], 16)) if m.group(1)[0] == 'x' else MAP[m.group(1)], s)


def main():
    if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
        print(__doc__.strip())
        sys.exit(0)
    raw, out = sys.argv[1], sys.argv[2]
    pat = re.compile(r'OutputDebugStringA "(.*)"(\.\.\.)?$')
    with open(out, 'w', encoding='latin-1', newline='\n') as o:
        for l in open(raw, encoding='latin-1'):
            m = pat.search(l.rstrip('\n'))
            if not m:
                continue
            o.write(unescape(m.group(1)) + ('...' if m.group(2) else '') + '\n')


if __name__ == '__main__':
    main()
