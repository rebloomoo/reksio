#!/usr/bin/env python3
"""lists what the games' scripts name and the engine has no code for: methods per object type, builtins,
element keys, signals, TYPEs, filter actions. reads the scripts, changes nothing.

usage: scan.py GAME_DIR [GAME_DIR...] [--known FILE]

the engine's names are the quoted upper case strings of src/, those of each type's own source files for
its methods. a name in a string proves little, a name in no string is a real miss. --known FILE lists
names to leave out, one per line: KIND TYPE^NAME, with why after a #. exit 1 when anything is left.

  -h, --help  this text
"""
import glob
import os
import re
import sys
import collections

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'winetrace'))
if '-h' in sys.argv[1:] or '--help' in sys.argv[1:]:
    print(__doc__.strip())
    sys.exit(0)


def source_names():
    per_file, every = {}, set()
    for p in glob.glob(ROOT + '/src/**/*.cpp', recursive=True) + glob.glob(ROOT + '/src/**/*.h', recursive=True):
        names = set(re.findall(r'"([A-Z_@][A-Z0-9_ ^]*)', open(p, errors='replace').read()))
        per_file[p] = names
        every |= names
    return per_file, every


def type_files(per_file):
    """TYPE -> the source files of its class, through registerType and make_unique"""
    out = {}
    for p in per_file:
        t = open(p, errors='replace').read()
        for m in re.finditer(r'registerType\("([A-Z_]+)"[^;]*?make_unique<(?:objects::)?(\w+)>', t, re.S):
            cls = m.group(2)
            fs = [q for q in per_file if re.search(r'\b' + cls + r'::call\(|\bclass ' + cls + r'\b', open(q, errors='replace').read())]
            out[m.group(1)] = fs or [p]
    return out


# TYPE -> (the dll's runner, the class with its call in src/). dll_names.txt is the dll's table per game
TYPE_CLASS = {
    'ANIMO': ('Animo', 'Animo'), 'ARRAY': ('Array', 'Array'), 'BEHAVIOUR': ('Behaviour', 'Behaviour'),
    'BOOL': ('Variable', 'Variable'), 'BUTTON': ('Button', 'Button'), 'CANVAS': ('Canvas', 'CanvasObject'),
    'CANVAS_OBSERVER': ('CanvasObserver', 'CanvasObserver'), 'CLASS': ('Class', 'ClassObj'),
    'COMPLEXCONDITION': ('BasicCondition', 'BasicCondition'), 'CONDITION': ('BasicCondition', 'BasicCondition'),
    'DATABASE': ('Database', 'Database'), 'DIALOG': ('Dialog', 'Dialog'), 'DOUBLE': ('Variable', 'Variable'),
    'EDITBOX': ('EditBox', 'EditBox'), 'FONT': ('Font', 'Font'), 'GRBUFFER': ('GrBuffer', 'GrBuffer'),
    'IMAGE': ('Image', 'Image'), 'INTEGER': ('Variable', 'Variable'), 'INTERNET': ('Internet', 'Internet'),
    'JOYSTICK': ('Joystick', 'Joystick'), 'KEYBOARD': ('Keyboard', 'Keyboard'), 'MOUSE': ('Mouse', 'Mouse'),
    'MULTIARRAY': ('MultiArray', 'MultiArray'), 'PATTERN': ('Pattern', 'PatternObject'), 'SCROLL': ('Scroll', 'ScrollObject'),
    'SEQUENCE': ('Sequence', 'Sequence'), 'SOUND': ('Sound', 'Sound'), 'STRING': ('Variable', 'Variable'),
    'STRUCT': ('Structure', 'Structure'), 'TEXT': ('Text', 'Text'), 'TIMER': ('Timer', 'Timer'),
    'VIRTUALGRAPHICSOBJECT': ('VirtualGraphicsObject', 'VirtualGfx'),
}
# only what the port really takes: an action the dll has and misc.h's StaticFilter kinds do not is a miss
PORTED_FILTERS = {'BLUR', 'COLORCHANNEL', 'GRAYSCALE', 'NEGATIVE', 'RANDOMJITTER', 'ROTATE', 'SCALE', 'WAVES'}
# CMC_Filter's createFilter actions (src/objects/filter.cpp)
PORTED_DYNAMIC_FILTERS = {'FADEIN', 'FADEOUT', 'FADEINOUT', 'PATH', 'WATER', 'WAVING'}
UNPORTED_TYPES = set()


def dll_names():
    out = collections.defaultdict(set)  # (kind, class, game) -> names
    for l in open(os.path.join(ROOT, 'tools', 'scriptscan', 'dll_names.txt')):
        if l.startswith('#') or not l.strip():
            continue
        kind, cls, games, name = l.split(None, 3)
        for g in (('rikn', 'rikwa') if games == 'both' else (games,)):
            out[(kind, cls, g)].add(name.strip())
    return out


def call_bodies():
    """class -> the upper case names compared inside its call (and callImpl, callLater: a run switch in two
    functions), not a string anywhere in its file"""
    out = collections.defaultdict(set)
    for p in glob.glob(ROOT + '/src/**/*.cpp', recursive=True):
        s = open(p, errors='replace').read()
        for m in re.finditer(r'^Value (\w+)::call(?:Impl|Later)?\(', s, re.M):
            e = s.find('\n}\n', m.end())
            out[m.group(1)] |= set(re.findall(r'"([A-Z_0-9@]+)"', s[m.end():e]))
    return out


def game_dir_name(path):
    return os.path.basename(path.rstrip('/'))


def game_of(path):
    return 'rikwa' if 'rikwa' in path.lower() else 'rikn'


def plain(path):
    import subprocess
    r = subprocess.run([sys.executable, '-I', ROOT + '/tools/winetrace/cnvcat.py', path], capture_output=True, text=True, errors='replace')
    return r.stdout


def main():
    args = [a for a in sys.argv[1:] if a != '--strict-keys']
    known = {}
    if '--known' in args:
        i = args.index('--known')
        for l in open(args[i + 1]):
            l = l.split('#')[0].strip()
            if l:
                known[l] = True
        del args[i:i + 2]
    per_file, every = source_names()
    tf = type_files(per_file)
    base = set()
    for p, n in per_file.items():
        if p.endswith('objects/object.cpp') or p.endswith('objects/object.h'):
            base |= n
    found = collections.defaultdict(set)  # (kind, type, name) -> where
    table = dll_names()
    bodies = call_bodies()
    wrong = []
    class_methods = set()
    dynamic = collections.defaultdict(set)
    for game in args:
        g = os.path.basename(game.rstrip('/'))
        files = [os.path.join(d, f) for d, _, fs in os.walk(game) for f in fs if f.lower().endswith(('.cnv', '.def', '.class'))]
        texts = {p: plain(p) for p in files}
        types = {}
        # what a class defines is a method of its instances, a group passes a method on to its members
        for p, t in texts.items():
            if p.lower().endswith('.class'):
                class_methods.update(m.upper() for m in re.findall(r'^OBJECT=(\S+)', t, re.M))
        for t in texts.values():
            for m in re.finditer(r'^([^:=\s]+):TYPE=(\w+)', t, re.M):
                types[m.group(1)] = m.group(2).upper()
        for p, t in texts.items():
            where = g + '/' + os.path.basename(p)
            local = dict(re.findall(r'^([^:=\s]+):TYPE=(\w+)', t, re.M))
            for line in t.split('\n'):
                m = re.match(r'^([^:=\s]+):([A-Z0-9_^$\-]+)=(.*)', line)
                if m:
                    o, k, v = m.groups()
                    ty = (local.get(o) or types.get(o) or '?').upper()
                    if k == 'TYPE':
                        found[('type', '', v.strip().upper())].add(where)
                        if v.strip().upper() in UNPORTED_TYPES:
                            wrong.append(('type not ported', v.strip().upper(), where))
                    elif k.startswith('ON'):
                        found[('signal', ty, k.split('^')[0])].add(where + ' ' + o)
                    else:
                        found[('key', ty, k.split('^')[0])].add(where + ' ' + o)
                    # the factories compare ACTION with operator==, case sensitive
                    if ty in ('STATICFILTER', 'FILTER') and k == 'ACTION':
                        act = v.strip()
                        found[('filter', ty, act.upper())].add(where + ' ' + o)
                        cls, ported = ('StaticFilter', PORTED_FILTERS) if ty == 'STATICFILTER' else ('Filter', PORTED_DYNAMIC_FILTERS)
                        if act not in table[('filter', cls, game_of(game_dir_name(game)))]:
                            wrong.append(('filter action not in the dll', ty + ' ' + act, where))
                        elif act not in ported:
                            wrong.append(('filter action not ported', ty + ' ' + act, where))
                code = m.group(3) if m else line
                for b in re.findall(r'@([A-Za-z_]+)\(', code):
                    found[('builtin', '', b.upper())].add(where)
                for tgt, meth in re.findall(r'([*\[\]"+|A-Za-z0-9_$\-]*)\^([A-Za-z0-9_$\[\]"+]+)\(', code):
                    meth = meth.upper()
                    if not re.fullmatch(r'[A-Z0-9_]+', meth):
                        dynamic[meth].add(where)
                        continue
                    # || in a condition ends the left side, it is no field
                    tgt = tgt.rsplit('||', 1)[-1]
                    tt = tgt.split('|')[0]
                    ty = (local.get(tt) or types.get(tt) or '?').upper() if re.fullmatch(r'[A-Za-z0-9_]+', tt) else '?'
                    # a field of a struct is a variable
                    if '|' in tgt:
                        ty = 'INTEGER'
                    found[('method', ty, meth)].add(where + ' ' + (tgt or '?'))
                    if ty in TYPE_CLASS:
                        runner, cls = TYPE_CLASS[ty]
                        game = game_of(game_dir_name(game))
                        known_dll = table[('method', runner, game)] | table[('method', 'Runner', game)]
                        if meth not in class_methods and meth not in known_dll:
                            wrong.append(('method not in the dll\'s table', ty + '^' + meth, where))
                        elif meth not in class_methods and meth not in bodies[cls] | bodies['Object']:
                            wrong.append(('method not in the port\'s call', ty + '^' + meth, where))
    left = collections.defaultdict(list)
    for (kind, ty, name), where in sorted(found.items()):
        if kind == 'type':
            ok = name in tf or name in every
        elif kind == 'builtin':
            ok = name in every
        elif kind in ('key', 'signal') and ty in tf and '--strict-keys' in sys.argv:
            own = set(base)
            for f in tf[ty]:
                own |= per_file[f]
            ok = name in own
        elif kind in ('signal', 'key', 'filter'):
            ok = name in every
        else:
            own = set(base)
            for f in tf.get(ty, []):
                own |= per_file[f]
            if ty == 'GROUP':
                ok = name in every or name in class_methods
            else:
                ok = name in own if ty in tf else name in every or name in class_methods
        tag = (ty + '^' if ty else '') + name
        if not ok and kind + ' ' + tag not in known:
            left[kind].append((tag, sorted(where)[:3], len(where)))
    n = 0
    for kind in left:
        print('== ' + kind)
        for tag, where, c in left[kind]:
            print(' ', tag, c, ', '.join(where))
            n += 1
    print('== dynamic method names (not checked)')
    for m, w in sorted(dynamic.items()):
        print(' ', m, ', '.join(sorted(w)[:2]))
    for why, tag, where in sorted(set(wrong)):
        if 'method ' + tag in known:
            continue
        print(' ', why + ':', tag, where)
        n += 1
    print('scanned', {k[0]: 0 for k in []} or len(found), 'names, left', n)
    return 1 if n else 0


sys.exit(main())
