# tools/preload_harness.sh's tables: per game a row per scene (entered from, time to its first picture, waits of
# 100 ms or more, their total, the worst with its file, the bytes it took), and the coverage (scenes in the game's
# manifest, measured, with waits; what the harness could not reach and why)
#   python3 -I tools/preload_table.py OUT [OUT2]   (two: before and after side by side)
import json, os, sys

if any(a in ('-h', '--help') for a in sys.argv[1:]):
    print('usage: python3 -I tools/preload_table.py OUT [OUT2]\n'
          "tools/preload_harness.sh's results as a table per game, a row per scene; two folders side by side (before, after)")
    sys.exit(0)


def load(d):
    out = {}
    for g in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        gd = os.path.join(d, g)
        if not os.path.isdir(gd) or g.startswith('ud.'):
            continue
        rows = {}
        for f in sorted(os.listdir(gd)):
            if not f.endswith('.json'):
                continue
            name = f[:-5]
            try:
                js = json.load(open(os.path.join(gd, f)))
            except Exception:
                rows[name] = {'error': 'no json'}
                continue
            row = next((o.get('row') for o in js if o.get('row')), None)
            rows[name] = row or {'error': 'no row (the walk did not finish)'}
        for f in sorted(os.listdir(gd)):
            if f.endswith('.log') and f[:-4] not in rows:
                tail = open(os.path.join(gd, f), errors='replace').read().strip().splitlines()[-1:] or ['']
                rows[f[:-4]] = {'error': tail[0][:120]}
        out[g] = rows
    return out


def cell(r):
    if not r:
        return '-', '-', '-', '-', '-'
    if 'error' in r:
        return 'not reached', '', '', r['error'], ''
    w = '%d ms %s' % (r['worst'][0], r['worst'][1].split('/')[-1]) if r.get('worst') else '-'
    return str(r['entryMs']), str(r['waits']), str(r['waitMs']), w, '%.1f' % (r['bytes'] / 1e6)


dirs = sys.argv[1:]
sets = [load(d) for d in dirs]
games = sorted(set(g for s in sets for g in s))
for g in games:
    scenes = sorted(set(k for s in sets for k in s.get(g, {})))
    print('\n### %s\n' % g)
    head = '| scene | from |'
    for d in dirs:
        b = os.path.basename(d.rstrip('/'))
        head += ' %s entry ms | waits | ms | worst | MB |' % b
    print(head)
    print('|---|---|' + '---|---|---|---|---|' * len(dirs))
    for sc in scenes:
        rs = [s.get(g, {}).get(sc) for s in sets]
        frm = next((r.get('from') for r in rs if r and 'from' in r), None)
        line = '| %s | %s |' % (sc, frm or '(own start)')
        for r in rs:
            line += ' %s | %s | %s | %s | %s |' % cell(r)
        print(line)
    for d, s in zip(dirs, sets):
        rows = s.get(g, {})
        ok = [r for r in rows.values() if 'error' not in r]
        print('\n%s: %d scenes measured, %d reached, %d with waits of 100 ms or more, %d waits, %d ms' % (
            os.path.basename(d.rstrip('/')), len(rows), len(ok), sum(1 for r in ok if r['waits']),
            sum(r['waits'] for r in ok), sum(r['waitMs'] for r in ok)))
        for k, r in sorted(rows.items()):
            if 'error' in r:
                print('  not reached: %s: %s' % (k, r['error']))
