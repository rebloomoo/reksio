#!/bin/sh
# the tas race: tab in a playback and the player's game runs live from that pass
# beside the movie's, the ghost (a second process of this program, tasrace.h), the two side by side in one 1600x600
# picture. "the tas race cant desync": the ghost's
# check lines are the plain playback's, pass for pass, whatever the player's game does, over a retry (tab again) and
# the way back to the playback (tab held 3 s). usage: tasrace_test.sh <bloomoo> <packed data> [MOVIE]
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasrace_test.sh BLOOMOO [PACKED_DATA] [MOVIE]
a strict risp movie of 1500 passes recorded headless (or MOVIE, any game's), played headless for its check lines,
then played in a hidden window: tab at frame 150 starts a race, random moves and clicks go to the player's game, tab
again starts it over from the same pass, tab held 3 s ends it. each ghost's check lines (BLOOMOO_RACE_CHECKS) equal
the plain playback's at every pass it ran; the playback after the race is in sync with them to the end. the race's
picture is 1600x600 (BLOOMOO_RACE_SHOT): its left half the player's picture, its right half the ghost's frame with the
movie's cursor, each but for its small name; back to 800x600 after it. the mouse (BLOOMOO_TRACEPOINTER): a press on
the right half never reaches the player's game, a move there takes the game's mouse to x 799, a press on the left half
is the game's pixel under it (the window's scales other than 1:1: tests/test_tas.cpp). sdl's dummy
audio, the saves in a folder of the test's own. exits 77 (skipped) without risp packed. ctest runs it as tasrace.

  -h, --help  this text

example:
  sh tests/shell/tasrace_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
MOVIE=${3:-}
[ -n "$MOVIE" ] || [ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T/tmp"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home" "$T/tmp"
if [ -z "$MOVIE" ]; then
    (export BLOOMOO_STRICT=1; SDL_VIDEODRIVER=dummy "$BIN" --data "$D" --game risp --headless --frames 1500 \
        --events "100:move:300,300;110:down;116:up;700:move:500,200;710:down;716:up" --tas-record "$T/m.tas" 2>"$T/rec" >/dev/null) ||
        { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
else
    cp "$MOVIE" "$T/m.tas"
fi
N=$(grep -m1 '^end ' "$T/m.tas" | cut -d' ' -f2)
SDL_VIDEODRIVER=dummy "$BIN" --data "$D" --headless --tas-play "$T/m.tas" --tas-no-verify --tas-verify-out "$T/plain.v" 2>"$T/plain" >/dev/null ||
    { echo "the plain playback failed"; tail -10 "$T/plain"; exit 1; }
# the player's game: moves and clicks at random places (the same every run), tab again, then tab held 3 s
K=$(python3 -I - <<'PY'
import random
r = random.Random(7)
# (the split picture up first: then a move and a press on the tas's half, one on the player's)
k = ['tab', 'wait:600', 'move:1200,300', 'press:1200,300', 'lift:1200,300', 'wait:100', 'move:400,301', 'press:400,301', 'lift:400,301', 'wait:100']
for i in range(60):
    x, y = r.randrange(800), r.randrange(600)
    k += ['move:%d,%d' % (x, y)] + (['press:%d,%d' % (x, y), 'lift:%d,%d' % (x, y)] if r.random() < 0.3 else []) + ['wait:20']
k += ['tab', 'wait:300']
for i in range(30):
    x, y = r.randrange(800), r.randrange(600)
    k += ['move:%d,%d' % (x, y), 'press:%d,%d' % (x, y), 'lift:%d,%d' % (x, y), 'wait:20']
k += ['tabdown', 'wait:3300', 'tabup']
print(' '.join(k))
PY
)
SDL_VIDEODRIVER=dummy BLOOMOO_HIDDENWINDOW=1 BLOOMOO_RACE_CHECKS="$T/ghost" BLOOMOO_RACE_SHOT="$T/split" BLOOMOO_TRACEPOINTER=1 "$BIN" --data "$D" --tas-play "$T/m.tas" --tas-verify "$T/plain.v" \
    --box-keys 150 "$K" --frames "$N" 2>"$T/race" >/dev/null || { echo "the race run failed"; tail -20 "$T/race"; exit 1; }
python3 -I - "$T" <<'PY'
import glob, os, re, struct, sys, zlib
T = sys.argv[1]


def png_rgba(path):
    # formats::encodePng's output: 8 bit rgba, one IDAT stream; the five filters undone (tests/shell/drawncursor_test.py)
    d = open(path, 'rb').read()
    o, idat, w, h = 8, b'', 0, 0
    while o < len(d):
        n, t = struct.unpack_from('>I4s', d, o)
        c = d[o + 8:o + 8 + n]
        if t == b'IHDR':
            w, h, depth, ctype = struct.unpack_from('>IIBB', c)
            assert depth == 8 and ctype == 6, (depth, ctype)
        elif t == b'IDAT':
            idat += c
        o += 12 + n
    raw, stride, rows, prev = zlib.decompress(idat), w * 4, [], bytearray(w * 4)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if f:
            for i in range(stride):
                a = line[i - 4] if i >= 4 else 0
                b = prev[i]
                c = prev[i - 4] if i >= 4 else 0
                if f == 1: line[i] = (line[i] + a) & 255
                elif f == 2: line[i] = (line[i] + b) & 255
                elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
                elif f == 4:
                    p = a + b - c
                    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                    line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line))
        prev = line
    return w, h, rows

t = open(os.path.join(T, 'race'), encoding='latin-1').read()
plain = open(os.path.join(T, 'plain.v')).read().split('\n')
bad = []
starts = re.findall(r'^race: the ghost from pass (\d+)$', t, re.M)
if len(starts) != 2 or starts[0] != starts[1]:
    bad.append('two ghosts from the same pass (a start, a retry): %s' % starts)
shown = re.findall(r"^race: the ghost's pass (\d+) shown beside the player's pass (\d+)$", t, re.M)
if len(shown) != 2:
    bad.append('each ghost shown beside the player\'s game: %s' % shown)
# the split picture: 1600x600 in the race, 800x600 again after it
sizes = re.findall(r'^video: the picture (\d+x\d+)$', t, re.M)
if not sizes or sizes[0] != '1600x600' or sizes[-1] != '800x600':
    bad.append('the picture 1600x600 in the race, 800x600 after it: %s' % sizes)
shots = re.findall(r"^race: split shot (\S+) (\d+)x(\d+), the ghost's pass (\d+), its mouse (-?\d+),(-?\d+), cursor shape (\d+) shown (\d)$", t, re.M)
if len(shots) != 2:
    bad.append('a split shot of each ghost: %s' % shots)
for base, sw, sh, gp, mx, my, shape, cur in shots:
    w, h, split = png_rgba(base + '.png')
    mw, mh, mine = png_rgba(base + '.mine.png')
    gw, gh, ghost = png_rgba(base + '.ghost.png')
    if (w, h, mw, mh, gw, gh) != (1600, 600, 800, 600, 800, 600):
        bad.append('%s: sizes %s' % (base, (w, h, mw, mh, gw, gh)))
        continue
    mx, my = int(mx), int(my)
    # each half its picture, but for the names (x 2..26, y 586..598) and on the right the movie's cursor (within 40 px
    # right and below its hot spot, 8 left and above)
    left_off = right_off = cursor_px = 0
    for y in range(600):
        lrow, rrow = split[y][:3200], split[y][3200:]
        if lrow != mine[y] or rrow != ghost[y]:
            for x in range(800):
                if 2 <= x < 26 and 586 <= y < 598:
                    continue
                if lrow[4 * x:4 * x + 4] != mine[y][4 * x:4 * x + 4]:
                    left_off += 1
                if rrow[4 * x:4 * x + 4] != ghost[y][4 * x:4 * x + 4]:
                    if mx - 8 <= x < mx + 40 and my - 8 <= y < my + 40:
                        cursor_px += 1
                    else:
                        right_off += 1
    print('%s: 1600x600, ghost pass %s, left half the player\'s (%d off), right half the ghost\'s (%d off, %d of its cursor at %d,%d)' %
          (os.path.basename(base), gp, left_off, right_off, cursor_px, mx, my))
    if left_off or right_off:
        bad.append('%s: %d pixels of the left half not the player\'s, %d of the right half not the ghost\'s' % (base, left_off, right_off))
    if cur == '1' and not cursor_px:
        bad.append('%s: the movie\'s cursor not drawn on the tas\'s half' % base)
# the mouse: the tas's half is no part of the player's game
if not re.search(r'^pointer: race press at 1200,300 on the tas\'s half, left out$', t, re.M):
    bad.append('a press on the tas\'s half not left out')
if not re.search(r'^pointer: game move 799,300 absolute$', t, re.M):
    bad.append('a move on the tas\'s half did not take the game\'s mouse to its right edge')
if not re.search(r'^pointer: race press at 400,301$', t, re.M):
    bad.append('a press on the player\'s half not at the game\'s pixel under it')
if re.search(r'^pointer: race press at (8\d\d|9\d\d|1\d\d\d),\d+$', t, re.M):
    bad.append('a press past x 799 reached the game')
for f in sorted(glob.glob(os.path.join(T, 'ghost-*'))):
    g = open(f).read().split('\n')
    n = same = 0
    for i, l in enumerate(g):
        if l and i < len(plain):
            n += 1
            same += l == plain[i]
    print('%s: %d passes checked, %d the plain playback\'s' % (os.path.basename(f), n, same))
    if n < 30 or same != n:
        bad.append('%s: %d of %d passes the plain playback\'s' % (os.path.basename(f), same, n))
if len(glob.glob(os.path.join(T, 'ghost-*'))) != 2:
    bad.append('two ghosts\' check lines')
if 'desync' in t.lower():
    bad.append('a desync said')
over = re.search(r'^race: over, the playback again at pass (\d+)$', t, re.M)
if not over:
    bad.append('tab held 3 s did not end the race')
elif not re.search(r'^tas: seek \d+ -> %s took' % over.group(1), t, re.M):
    bad.append('the playback did not come back at pass %s' % over.group(1))
if not re.search(r'^tas: in sync, \d+ passes checked$', t, re.M):
    bad.append('the playback after the race not in sync')
if bad:
    print('failed: ' + '; '.join(bad)); sys.exit(1)
print('tasrace: ok')
PY
