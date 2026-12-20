#!/usr/bin/env python3
"""the scripts of the games name nothing the engine has no code for: tools/scriptscan/scan.py over the game
folders next to the repository, with its list of known names. skips (77) without them.

usage: scriptscan_test.py

  -h, --help  this text
"""
import os
import subprocess
import sys
import tempfile

if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
    print(__doc__.strip())
    sys.exit(0)
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
scan = os.path.join(root, 'tools', 'scriptscan', 'scan.py')
# a name nobody has must be found
with tempfile.TemporaryDirectory() as d:
    with open(os.path.join(d, 'x.cnv'), 'w') as f:
        f.write('OBJECT=V\nV:TYPE=INTEGER\nOBJECT=B\nB:TYPE=BEHAVIOUR\nB:CODE={V^NOSUCHMETHOD(1);}\n'
                'OBJECT=F\nF:TYPE=STATICFILTER\nF:ACTION=NOSUCHACTION\n')
    r = subprocess.run([sys.executable, '-I', scan, d], capture_output=True, text=True)
    assert r.returncode == 1 and 'INTEGER^NOSUCHMETHOD' in r.stdout and 'NOSUCHACTION' in r.stdout, r.stdout
# a name real at another type, an action in lower case
# (the factories compare with operator==, case sensitive), FILTER and EXPRESSION elements (both made now)
with tempfile.TemporaryDirectory() as d:
    with open(os.path.join(d, 'x.cnv'), 'w') as f:
        f.write('OBJECT=V\nV:TYPE=INTEGER\nOBJECT=B\nB:TYPE=BEHAVIOUR\nB:CODE={V^SETMUSICVOLUME(1);}\n'
                'OBJECT=F\nF:TYPE=STATICFILTER\nF:ACTION=rotate\nOBJECT=G\nG:TYPE=FILTER\nG:ACTION=FADEIN\n'
                'OBJECT=H\nH:TYPE=FILTER\nH:ACTION=NOSUCHFADE\nOBJECT=E\nE:TYPE=EXPRESSION\n'
                'OBJECT=K\nK:TYPE=STATICFILTER\nK:ACTION=GRAYSCALE\n')
    r = subprocess.run([sys.executable, '-I', scan, d], capture_output=True, text=True)
    assert r.returncode == 1 and 'INTEGER^SETMUSICVOLUME' in r.stdout, r.stdout
    assert 'not in the dll: STATICFILTER rotate' in r.stdout and 'FADEIN' not in r.stdout, r.stdout
    assert 'not in the dll: FILTER NOSUCHFADE' in r.stdout and 'type not ported: EXPRESSION' not in r.stdout, r.stdout
    assert 'type not ported: FILTER' not in r.stdout and 'GRAYSCALE' not in r.stdout, r.stdout
parent = subprocess.run(['git', '-C', root, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True).stdout.strip()
parent = os.path.dirname(os.path.dirname(parent)) if parent.endswith('/.git') else os.path.dirname(root)
games = [os.path.join(parent, g) for g in ('RiKN-Patched', 'RiKwA-Patched') if os.path.isdir(os.path.join(parent, g))]
if not games:
    print('no game folders')
    sys.exit(77)
r = subprocess.run([sys.executable, '-I', scan, *games, '--known', os.path.join(root, 'tools', 'scriptscan', 'known.txt')], capture_output=True, text=True)
print(r.stdout)
sys.exit(r.returncode)
