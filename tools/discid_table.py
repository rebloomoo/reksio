# discid_table.py DUMP OUT: platform/discid_table.inc from test_discid.cpp's dump (BLOOMOO_DISCID_DUMP), one row
# per port: the scene set of its application.def and its engine build, from the folders the ports are made of
import filecmp
import os
import sys

if len(sys.argv) != 4 or sys.argv[1] in ('-h', '--help'):
    print("""usage: tools/discid_table.py DUMP GAMES OUT
writes src/platform/discid_table.inc (OUT) from test_discid.cpp's dump of the port folders (DUMP): each port's
engine build, the scene set of its application.def and its data print; the original release's data print too where
its dane/ (in GAMES, the folder of the game folders) is the patched one's byte for byte but for files the patch adds

  -h, --help  this text

example:
  BLOOMOO_DISCID_DUMP=/tmp/d.tsv build/mac/bloomoo_tests --source-file='*/test_discid.cpp'
  python3 tools/discid_table.py /tmp/d.tsv .. src/platform/discid_table.inc""")
    sys.exit(0 if len(sys.argv) > 1 and sys.argv[1] in ('-h', '--help') else 2)

PORTS = {'RiKN-Patched': 'rikn', 'RiKwA-Patched': 'rikwa', 'RiWC-Patched': 'riwc', 'RiC-Patched': 'ric',
         'RiU-piklib71': 'riu', 'RiSP-piklib61': 'risp'}
# the original releases on the same engine builds (the patched dlls differ only in the no-cd check and the seed)
ORIGINALS = {'RiKN-Original': 'rikn', 'RiKwA-Original': 'rikwa', 'RiWC-Original': 'riwc', 'RiC-Original': 'ric'}
src = None
orig = None
rows = {}
originals = {}
for line in open(sys.argv[1], encoding='latin-1'):
    f = line.rstrip('\n').split('\t')
    if f[0] == 'src':
        src = PORTS.get(f[1])
        orig = ORIGINALS.get(f[1])
        if src: rows[src] = {'scenes': []}
    elif orig and f[0] == 'data':
        originals[orig] = f[1]
    elif src and f[0] == 'build':
        rows[src].update(dll=f[1], stamp=int(f[2]), functions=int(f[3]), nameSet=f[5])
    elif src and f[0] == 'data':
        rows[src]['data'] = f[1]
    elif src and f[0] == 'scene':
        rows[src]['scenes'].append(f[1])

def dane(root):
    out = {}
    for c in ('dane', 'Dane', 'DANE'):
        d = os.path.join(root, c)
        if not os.path.isdir(d): continue
        for p, _, fs in os.walk(d):
            for f in fs:
                if f.startswith('.') or f.lower() in ('thumbs.db', 'desktop.ini'): continue
                full = os.path.join(p, f)
                out[os.path.relpath(full, d).lower()] = full
    return out


# the original release counts as the packed game's data only when the patch merely added files to it
games = sys.argv[2]
for folder, g in ORIGINALS.items():
    patched = [k for k, v in PORTS.items() if v == g][0]
    o, p = dane(os.path.join(games, folder)), dane(os.path.join(games, patched))
    if not o or any(k not in p or not filecmp.cmp(o[k], p[k], shallow=False) for k in o):
        originals.pop(g, None)
missing = set(PORTS.values()) - set(rows)
if missing: sys.exit('no dump for ' + ', '.join(sorted(missing)))
with open(sys.argv[3], 'w', encoding='latin-1') as out:
    out.write('// made by tools/discid_table.py from test_discid.cpp\'s dump of the port folders: game, its dll\'s name,\n')
    out.write('// TimeDateStamp, NumberOfFunctions, export name set, data print, original release data print (discid.h), the scenes of its application.def\n')
    for g in PORTS.values():
        r = rows[g]
        sc = ', '.join('"%s"' % s.replace('\\', '\\\\').replace('"', '\\"') for s in r['scenes'])
        out.write('{"%s", "%s", %du, %du, 0x%sull, 0x%sull, 0x%sull, {%s}},\n' % (g, r['dll'], r['stamp'], r['functions'], r['nameSet'], r['data'],
                                                         originals.get(g, '0' * 16), sc))
