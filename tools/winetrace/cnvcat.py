#!/usr/bin/env python3
"""prints a game .cnv / .def / .seq / .class as plain text (CTextCoder, "{<C:n>}" files), for
reading the scripts while comparing traces. plain files are printed as they are.

usage: cnvcat.py FILE...

  -h, --help  this text

example:
  tools/winetrace/cnvcat.py ../RiKN-Patched/dane/game/przygoda/start/start.cnv
"""
import sys


def off(i):
    # CTextCoder::getOffset 0x1000226b
    return ((i + 2) // 2) * (-1 if i % 2 else 1)


def decode(data):
    nl = data.find(b'\n')
    first = data[:nl if nl >= 0 else len(data)]
    if not (first.startswith(b'{<C:') or first.startswith(b'{<D:')):
        return data.decode('latin-1')
    cycle = int(first[4:first.index(b'>')])
    body = data[nl + 1:].replace(b'\r\n', b'').replace(b'\n', b'')
    out, key = [], 0
    for chunk in body.split(b'<E>')[:-1]:
        s = bytearray()
        for c in chunk:
            s.append((c - off(key)) & 0xff)
            key = 0 if key == cycle - 1 else key + 1
        out.append(s.decode('latin-1'))
    return '\n'.join(out)


if __name__ == "__main__":
  if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
      print(__doc__.strip())
      sys.exit(0)
  for f in sys.argv[1:]:
      print(decode(open(f, "rb").read()))
