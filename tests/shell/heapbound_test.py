#!/usr/bin/env python3
"""rikwa's RTYPE holds its memory: a throwaway copy of the game started at RTYPE (startat.py, level 1), the
native runner headless for FRAMES frames (default 10 min) with the matrix's key walk (keys.py 400 30 110 21:
moves and shots) and FIXEDRANDOM, BLOOMOO_HEAPLOG's line every 60 frames. the scene stays RTYPE, the animations
stay the pools __INIT__ cloned (no object per shot or enemy), and malloc's bytes in use after the first 10 s
move less than SPREAD mb, the last minute's mean is at most DRIFT mb over the second minute's, and all stay
under MAX mb. the scene is entered again on each lost life; when each visit kept its parsed cnv
(Engine::defs) the bytes went 106 to 113 mb over 10 min (7 mb of spread, 5.5 of drift), 0.3 mb of spread
and no drift since. the runner counts the blocks in use one by one with its decodes done, so the same run
gives the same line each time, on a busy machine too (malloc's own sum moved up to 5 mb by the load).

usage: heapbound_test.py BLOOMOO RIKWA_DIR [FRAMES]
exits 77 (skipped) without the game folder, or where the runner has no heap count (not macos).

example:
  python3 -I tests/shell/heapbound_test.py build/mac/bloomoo ../RiKwA-Patched 36000
"""
import os, shutil, subprocess, sys, tempfile

if len(sys.argv) < 3 or '-h' in sys.argv or '--help' in sys.argv:
    print(__doc__.strip())
    sys.exit(0 if '-h' in sys.argv or '--help' in sys.argv else 2)
binary, game = sys.argv[1], sys.argv[2]
frames = int(sys.argv[3]) if len(sys.argv) > 3 else 36000
SPREAD, DRIFT, MAX = 2, 1, 192
if not os.path.isfile(os.path.join(game, 'dane', 'game', 'przygoda', 'Rtype', 'Rtype.cnv')):
    print('skipped: no RiKwA at ' + game)
    sys.exit(77)
tools = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools', 'winetrace')
work = tempfile.mkdtemp(prefix='heapbound')
try:
    copy = os.path.join(work, 'game')
    # an apfs clone where it can be, a copy elsewhere; the original is never written
    if subprocess.run(['cp', '-cR', game, copy], stderr=subprocess.DEVNULL).returncode != 0:
        shutil.copytree(game, copy)
    subprocess.run([sys.executable, '-I', os.path.join(tools, 'startat.py'), copy, 'RTYPE', 'GSAVE^SET("RTYPE_LEVEL",1);'],
                   check=True, stdout=subprocess.DEVNULL)
    events = subprocess.run([sys.executable, '-I', os.path.join(tools, 'keys.py'), '400', '30', '110', '21', '200,208,203,205', '120'],
                            check=True, capture_output=True, text=True).stdout.strip()
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', SDL_AUDIO_DRIVER='dummy', SDL_VIDEO_DRIVER='dummy', BLOOMOO_HEAPLOG='1', BLOOMOO_FIXEDRANDOM='1')
    r = subprocess.run([binary, '--data', copy, '--game', 'rikwa', '--save', os.path.join(work, 'save'), '--headless',
                        '--frames', str(frames), '--events', events], env=env, capture_output=True, text=True, errors='replace')
    rows = []
    for line in r.stderr.splitlines():
        f = line.split()
        # heap frame N scene S/BOARD used U top T anims A
        if len(f) == 11 and f[0] == 'heap':
            rows.append((int(f[2]), f[4].split('/')[0], float(f[6]), int(f[10])))
finally:
    shutil.rmtree(work, ignore_errors=True)
assert r.returncode == 0, 'the run failed: %d\n%s' % (r.returncode, r.stderr[-2000:])
assert len(rows) >= frames // 60, 'heap lines: %d of %d' % (len(rows), frames // 60)
if not any(u for _, _, u, _ in rows):
    print('skipped: this runner counts no heap')
    sys.exit(77)
scenes = sorted({s for _, s, _, _ in rows})
assert scenes == ['RTYPE'], 'scenes: %s' % scenes
anims = sorted({a for _, _, _, a in rows})
assert len(anims) == 1, 'the animations changed in number: %s' % anims
used = [u / 1048576 for f, _, u, _ in rows if f >= 600]
lo, hi = min(used), max(used)
print('RTYPE %d frames: %d animations, used %.1f to %.1f mb after 10 s' % (frames, anims[0], lo, hi))
assert hi - lo < SPREAD, 'used moved %.1f mb (bound %d)' % (hi - lo, SPREAD)
assert hi < MAX, 'used %.1f mb (bound %d)' % (hi, MAX)
if len(used) >= 120:
    second = sum(used[50:110]) / 60
    last = sum(used[-60:]) / 60
    print('second minute %.1f mb, last %.1f mb' % (second, last))
    assert last - second < DRIFT, 'used went up %.1f mb (bound %d)' % (last - second, DRIFT)
print('heapbound: ok')
