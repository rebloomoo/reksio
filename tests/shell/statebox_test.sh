#!/bin/sh
# the game options box's save states on the desktop (gamebox.h, stateslots.h): saved from the box, loaded from it
# after a new start, refused. driven by its keys (--box-keys). usage: statebox_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/statebox_test.sh BLOOMOO [PACKED_DATA]
rikwa: escape opens the box, "save state" saves a state into a slot, states-rikwa/rikwa-state-<YYYY-MM-DD_HH-MM-SS>.zip beside the save folder (its game and saved time)
(state.json, state.bin, a 200 x 150 thumb.webp and the cursor, cursor.webp, the save folder under saves/). the app quits; a new start opens the box, the slot's "load" starts
the game again from the slot at once, as the page's, its picture darker with "loading save state..." until the game
that starts again draws: the loaded line is the saved one (frame, pass, clock, scene).
then a slot of another game and one of another release as the newest: "not loaded: ..." in the box's message, the
game goes on. then six slots: the list held on a button and moved with the mouse scrolls by what it moved and
loads nothing, with no sound; the scrollbar's thumb dragged, and a press on its track. sdl's dummy drivers, the saves in a folder of the test's own (--save), the states beside it.
exits 77 (skipped) without rikwa's packed data or the launcher's files. ctest runs it as statebox.

  -h, --help  this text

example:
  sh tests/shell/statebox_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
if [ ! -f "$D/launcher/index.txt" ] || [ ! -d "$D/rikwa" ]; then
    echo "no rikwa or launcher packed here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini"
# a run that would write the user's application data stops instead (saveroot_test.sh)
export BLOOMOO_NOPREF=1
# a press that goes onto "download save" or "load save" never waits for a person at sdl's real dialog: cancelled
export BLOOMOO_DIALOG_SAVE=- BLOOMOO_DIALOG_OPEN=-
S="$T/save"
mkdir -p "$S"
run() {
    out=$1
    shift
    "$BIN" --data "$D" --save "$S" "$@" 2>"$T/log-$out" >/dev/null || { echo "the run $out failed"; tail -20 "$T/log-$out"; exit 1; }
}
has() { grep -q "$2" "$T/log-$1" || { echo "$1: no line $2"; grep -v '^video: ' "$T/log-$1" | tail -20; exit 1; }; }
hasnt() { if grep -q "$2" "$T/log-$1"; then echo "$1: a line $2"; grep -v '^video: ' "$T/log-$1" | tail -20; exit 1; fi; }

# saved from the box: escape, down to "save state" (download save, load save, save state), enter
run save --game rikwa --frames 160 --box-keys 100 "escape down down down down down return"
has save '^state: saved at frame '
has save '^state box: state saved ('
# named by its game and saved time, local
SLOT=$(ls "$T"/states-rikwa/*.zip 2>/dev/null | head -1)
[ -n "$SLOT" ] || { echo "no slot beside the save folder"; find "$T" -name '*.zip'; exit 1; }
basename "$SLOT" | grep -Eq '^rikwa-state-[0-9]{4}-[0-9]{2}-[0-9]{2}_[0-9]{2}-[0-9]{2}-[0-9]{2}\.zip$' || { echo "the slot's name is not its game and saved time: $SLOT"; exit 1; }
python3 -I - "$SLOT" <<'EOF2' || exit 1
import json, struct, sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
names = sorted(z.namelist())
# (and the save folder as it was, saves/<path>)
assert [n for n in names if not n.startswith('saves/')] == ['cursor.webp', 'screenshot.webp', 'state.bin', 'state.json', 'thumb.webp'], names
assert 'saves/' in names, names
meta = json.loads(z.read('state.json'))
assert meta['game'] == 'rikwa' and meta['release'] == 'packed', meta
assert z.read('state.bin')[:4] == b'BMST'
t = z.read('thumb.webp')
assert t[:4] == b'RIFF' and t[8:12] == b'WEBP' and t[12:16] == b'VP8 ', t[:16]
w, h = struct.unpack('<HH', t[26:30])
assert (w & 0x3fff, h & 0x3fff) == (200, 150), (w, h)
EOF2
saved=$(sed -n 's/^state: saved at \(frame .*\)$/\1/p' "$T/log-save" | head -1)

# a new start: escape, down to the first slot's "load" (download save, load save, save state, it), enter: at once, as the page's slot load, the game starts again from it
export BLOOMOO_LOADSHOT="$T/loading"
run load --game rikwa --frames 400 --box-keys 60 "escape down down down down down down return" --shot 300 "$T/after.png"
unset BLOOMOO_LOADSHOT
has load "^state box: load slot $(basename "$SLOT")\$"
# the load shows from its start: the picture 20% darker, "loading save state..." in the overlay's
# note at its middle; the restarted game's own picture after it, no note
has load '^state: loading shown at frame '
# the cursor at the state's own point for the whole load (rikwa's is the system's: warped there as the load starts)
point=$(python3 -I -c 'import json, sys, zipfile; m = json.loads(zipfile.ZipFile(sys.argv[1]).read("state.json")); print("%d,%d" % (m["mouseX"], m["mouseY"]))' "$SLOT")
has load "^state: loading shown at frame [0-9]*, the cursor at $point\$"
python3 -I - "$T/loading.png" "$T/after.png" <<'EOF2' || exit 1
import struct, sys, zlib
def png(path):
    b = open(path, 'rb').read()
    assert b[:8] == b'\x89PNG\r\n\x1a\n'
    i, idat, w = 8, b'', 0
    while i < len(b):
        n, t = struct.unpack('>I4s', b[i:i + 8])
        if t == b'IHDR': w, h, depth, ctype = struct.unpack('>IIBB', b[i + 8:i + 18])
        if t == b'IDAT': idat += b[i + 8:i + 8 + n]
        i += 12 + n
    assert depth == 8 and ctype in (2, 6), (depth, ctype)
    bpp = 4 if ctype == 6 else 3
    raw, rows, prev = zlib.decompress(idat), [], bytearray(w * bpp)
    for y in range(h):
        f, line = raw[y * (w * bpp + 1)], bytearray(raw[y * (w * bpp + 1) + 1:(y + 1) * (w * bpp + 1)])
        for x in range(len(line)):
            a = line[x - bpp] if x >= bpp else 0
            c = prev[x - bpp] if x >= bpp else 0
            p = a + prev[x] - c
            pr = a if abs(p - a) <= abs(p - prev[x]) and abs(p - a) <= abs(p - c) else prev[x] if abs(p - prev[x]) <= abs(p - c) else c
            line[x] = (line[x] + (0, a, prev[x], (a + prev[x]) // 2, pr)[f]) & 255
        rows.append(line)
        prev = line
    return w, h, bpp, rows
def note(path):
    w, h, bpp, rows = png(path)
    assert (w, h) == (800, 600), (w, h)
    # the note's box: 21 letters, 138 x 18 at the middle (331, 291)
    dark = white = 0
    for y in range(291, 309):
        for x in range(331, 469):
            r, g, b = rows[y][x * bpp:x * bpp + 3]
            dark += (r, g, b) == (33, 32, 33)
            white += min(r, g, b) == 255
    return dark, white
dark, white = note(sys.argv[1])
assert dark > 138 * 18 // 2 and white > 100, ('no note while it loads', dark, white)
dark, white = note(sys.argv[2])
assert dark < 138 * 18 // 4, ('the note is still there after the load', dark, white)
EOF2
hasnt load 'load this state?'
has load '^state: dropped, the game starts again from it$'
has load '^restart: rikwa starts again$'
loaded=$(sed -n 's/^state: loaded at \(frame .*\)$/\1/p' "$T/log-load" | head -1)
[ -n "$saved" ] && [ "$saved" = "$loaded" ] || { echo "saved: $saved"; echo "loaded: $loaded"; exit 1; }

# refused: a state of another game, then one of another release, as the newest slot; the game goes on
python3 -I - "$T/states-rikwa" <<'EOF2'
import json, struct, sys, time, zipfile
# (newer than the saved one: the list goes by the saved time)
for n, game, release in ((5, 'rikn', 'packed'), (6, 'rikwa', 'disc-45f53c61-3d4ab6e9b1528f6a')):
    with zipfile.ZipFile('%s/%d.zip' % (sys.argv[1], n), 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('state.json', json.dumps({'format': 1, 'game': game, 'savedAt': int(time.time()) + 1000, 'scene': 'X', 'release': release}))
        z.writestr('state.bin', b'BMST' + struct.pack('<I', 1))
EOF2
run release --game rikwa --frames 160 --box-keys 60 "escape down down down down down down return"
has release '^state box: not loaded: this state is from another disc or data release and cannot be loaded$'
hasnt release '^state: dropped, the game starts'
hasnt release '^restart:'
rm "$T/states-rikwa/6.zip"
run other --game rikwa --frames 160 --box-keys 60 "escape down down down down down down return"
has other '^state box: not loaded: this is a state of another game (rikn)$'
hasnt other '^state: dropped, the game starts'
hasnt other '^restart:'

# the list held and moved with the mouse, as sdl gives the events: six slots, the list 210 px high
# from y 256 (the pane at y 118: 56 + 3 lines + 210 + 8 high). pressed on the first slot's "load" (y 299) and moved
# up: past 6 px it scrolls by what the pointer moved, the lift loads nothing, no hover or click sound while it drags
rm -f "$T/states-rikwa/5.zip"
for n in 2 3 4 6 7; do cp "$SLOT" "$T/states-rikwa/$n.zip"; done
run drag --game rikwa --frames 150 --box-keys 60 "escape move:250,329 press:250,329 move:250,325 move:250,315 move:250,295 move:250,269 lift:250,269 wait"
grep '^box:' "$T/log-drag" > "$T/drag"
sed -n 2p "$T/drag" | grep -q '^box: scroll 0 hover 6 ' || { echo "drag: the load button not hovered before the press"; cat "$T/drag"; exit 1; }
sed -n 4p "$T/drag" | grep -q '^box: scroll 0 ' || { echo "drag: 4 px scrolled"; cat "$T/drag"; exit 1; }
sed -n 5p "$T/drag" | grep -q '^box: scroll 14 hover -1 .* dragging$' || { echo "drag: 14 px"; cat "$T/drag"; exit 1; }
sed -n 6p "$T/drag" | grep -q '^box: scroll 34 hover -1 .* dragging$' || { echo "drag: 34 px"; cat "$T/drag"; exit 1; }
sed -n 7p "$T/drag" | grep -q '^box: scroll 60 hover -1 .* dragging$' || { echo "drag: 60 px"; cat "$T/drag"; exit 1; }
sed -n 8p "$T/drag" | grep -q '^box: scroll 60 ' || { echo "drag: the lift moved it"; cat "$T/drag"; exit 1; }
# the sounds: the hover of the load button before the press, none after it
[ "$(sed -n 2p "$T/drag" | sed 's/.* sounds \([0-9]*\) clicks \([0-9]*\).*/\1 \2/')" = "$(sed -n 8p "$T/drag" | sed 's/.* sounds \([0-9]*\) clicks \([0-9]*\).*/\1 \2/')" ] ||
    { echo "drag: a sound while it dragged"; cat "$T/drag"; exit 1; }
hasnt drag '^state box: load slot'
hasnt drag '^restart:'
# the bar: its thumb (x 714 to 716, 122 px of the 210, 88 px to travel for 150 of scroll) grabbed on it,
# in its wider strip, and moved down 44 px: 75 px of scroll; a press on the track under the thumb puts its middle there
run bar --game rikwa --frames 150 --box-keys 60 "escape move:714,330 press:714,330 move:714,352 move:714,374 lift:714,374 wait press:714,490 lift:714,490 wait"
grep '^box:' "$T/log-bar" > "$T/bar"
sed -n 5p "$T/bar" | grep -q '^box: scroll 75 hover -1 .* dragging$' || { echo "bar: 75 px"; cat "$T/bar"; exit 1; }
sed -n 6p "$T/bar" | grep -q '^box: scroll 75 ' || { echo "bar: the lift moved it"; cat "$T/bar"; exit 1; }
sed -n 8p "$T/bar" | grep -q '^box: scroll 150 ' || { echo "bar: the track press"; cat "$T/bar"; exit 1; }
hasnt bar '^state box: load slot'
# the cursor kept with the state: a save keeps the cursor as the game shows it (cursor.webp, its
# place and hot point in state.json); a load draws it over the dim from the dim's first picture on, at the state's
# point, as the started game will show it: its pixels there are the started game's own cursor's (.started, the
# first picture after the load). the running game's own hand is left out of the dim (.clean). saved with the mouse
# at 600,400, loaded with it at 200,150. a state of before (no cursor.webp) falls back: the started game's first
# picture darkened with its cursor (.first)
cat > "$T/png.py" <<'EOF2'
import struct, zlib
def png(path):
    b = open(path, 'rb').read()
    i, idat = 8, b''
    while i < len(b):
        n, t = struct.unpack('>I4s', b[i:i + 8])
        if t == b'IHDR': w, h, depth, ctype = struct.unpack('>IIBB', b[i + 8:i + 18])
        if t == b'IDAT': idat += b[i + 8:i + 8 + n]
        i += 12 + n
    bpp = 4 if ctype == 6 else 3
    raw, rows, prev = zlib.decompress(idat), [], bytearray(w * bpp)
    for y in range(h):
        f, line = raw[y * (w * bpp + 1)], bytearray(raw[y * (w * bpp + 1) + 1:(y + 1) * (w * bpp + 1)])
        for x in range(len(line)):
            a = line[x - bpp] if x >= bpp else 0
            c = prev[x - bpp] if x >= bpp else 0
            p = a + prev[x] - c
            pr = a if abs(p - a) <= abs(p - prev[x]) and abs(p - a) <= abs(p - c) else prev[x] if abs(p - prev[x]) <= abs(p - c) else c
            line[x] = (line[x] + (0, a, prev[x], (a + prev[x]) // 2, pr)[f]) & 255
        rows.append(line)
        prev = line
    return w, h, (lambda x, y: tuple(rows[y][x * bpp:x * bpp + bpp]))
# a pixel as the game's 16 bits have it (the pictures widen them by repeating the bits, the kept cursor by scaling)
q = lambda p: (p[0] >> 3, p[1] >> 2, p[2] >> 3)
def dim(p):
    r, g, b = p[0] >> 3, p[1] >> 2, p[2] >> 3
    r, g, b = (r * 4 + 2) // 5, (g * 4 + 2) // 5, (b * 4 + 2) // 5
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))
note = lambda x, y: 331 <= x < 469 and 291 <= y < 309
EOF2
cat > "$T/keptcheck.py" <<'EOF2'
import json, os, sys, zipfile
sys.path.insert(0, os.path.dirname(sys.argv[0]))
from png import png, dim, note, q
f, zp = sys.argv[1], sys.argv[2]
m = json.loads(zipfile.ZipFile(zp).read('state.json'))
cx, cy = m['cursorX'], m['cursorY']
assert 'cursor.webp' in zipfile.ZipFile(zp).namelist(), 'cursor.webp beside the state'
kw, kh, kept = png(f + '.kept.png')
_, _, load = png(f + '.png')
_, _, started = png(f + '.started.png')
solid = [(x, y) for y in range(kh) for x in range(kw) if kept(x, y)[3] == 255 and 0 <= cx + x < 800 and 0 <= cy + y < 600 and not note(cx + x, cy + y)]
assert len(solid) >= 20, ('a cursor kept', kw, kh, len(solid))
over = sum(q(load(cx + x, cy + y)) == q(kept(x, y)) for x, y in solid)
same = sum(q(started(cx + x, cy + y)) == q(kept(x, y)) for x, y in solid)
print('kept cursor %dx%d at %d,%d (hot %d,%d): %d solid px, %d over the dim as kept, %d the started game\'s own' % (kw, kh, cx, cy, m['cursorHotX'], m['cursorHotY'], len(solid), over, same))
assert over == len(solid), 'the kept cursor over the dim, not darkened'
assert same == len(solid), 'the kept cursor is the started game\'s own cursor, same pixels, same place'
if os.path.exists(f + '.screen.png'):
    # the picture kept with the state (screenshot.webp): the dim is it darkened, pixel for pixel, and it is the started
    # game's own first picture but for its cursor (no jump at the hand over)
    _, _, screen = png(f + '.screen.png')
    names = zipfile.ZipFile(zp).namelist()
    assert 'screenshot.webp' in names, names
    size = zipfile.ZipFile(zp).getinfo('screenshot.webp').file_size
    incursor = lambda x, y: cx <= x < cx + kw and cy <= y < cy + kh
    off = [(x, y) for y in range(600) for x in range(800) if not note(x, y) and not incursor(x, y) and q(load(x, y)) != q(dim(screen(x, y)))]
    jump = [(x, y) for y in range(600) for x in range(800) if not incursor(x, y) and q(started(x, y)) != q(screen(x, y))]
    print('kept picture: screenshot.webp %d bytes, the zip %d; the dim from it: %d px off; the started game\'s first picture: %d px other than it' %
          (size, os.path.getsize(zp), len(off), len(jump)))
    assert not off, ('the dim is the kept picture darkened', off[:5])
    assert not jump, ('the started game shows the kept picture', jump[:5])
elif os.path.exists(f + '.clean.png'):
    # the rest of the dim: the running game's picture without its hand, darkened
    _, _, clean = png(f + '.clean.png')
    _, _, before = png(f + '.before.png')
    off = [(x, y) for y in range(0, 600, 3) for x in range(0, 800, 3) if not note(x, y) and not (cx <= x < cx + kw and cy <= y < cy + kh) and q(load(x, y)) != q(dim(clean(x, y)))]
    assert not off, ('the dim', off[:5])
    running = [(x, y) for y in range(600) for x in range(800) if q(before(x, y)) != q(clean(x, y))]
    if len(sys.argv) > 3:
        # the running game's hand is another picture than the state's
        rx, ry = min(p[0] for p in running), min(p[1] for p in running)
        diff = sum(q(before(rx + x, ry + y)) != q(kept(x, y)) for x, y in solid if rx + x < 800 and ry + y < 600)
        print('the running hand at %d,%d differs from the kept one in %d of its %d solid px' % (rx, ry, diff, len(solid)))
        assert diff > 0, 'a state whose cursor is another than the running game\'s'
EOF2
keptcheck() {
    name=$1 g=$2 frames=$3 at=$4 extra=$5 point=${6:-600,400}
    [ -d "$D/$g" ] || return 0
    H="$T/kept-$name"
    mkdir -p "$H/save"
    "$BIN" --data "$D" --save "$H/save" --game "$g" --frames $((at + 70)) $extra --box-keys "$at" "move:$point wait wait wait escape ${savekeys:-down down down down down return}" \
        2>"$T/log-kept-$name-save" >/dev/null || { echo "the run kept-$name-save failed"; tail -20 "$T/log-kept-$name-save"; exit 1; }
    has "kept-$name-save" '^state box: state saved ('
    export BLOOMOO_LOADSHOT="$H/load" BLOOMOO_TRACEPRESENT=1
    "$BIN" --data "$D" --save "$H/save" --game "$g" --frames "$frames" --box-keys 60 "move:200,150 wait wait wait escape down down down down down down return" \
        2>"$T/log-kept-$name-load" >/dev/null || { echo "the run kept-$name-load failed"; tail -20 "$T/log-kept-$name-load"; exit 1; }
    unset BLOOMOO_LOADSHOT BLOOMOO_TRACEPRESENT
    has "kept-$name-load" '^state: the kept cursor '
    # the started game's first picture is the state's own: no pass has run before it, however slow the machine (the
    # picture below is then the kept one whatever the scene's animations do next: under load the first loop turn ran
    # up to 50 ms of passes first, rikwa CUTSCENKI's ANN0 a frame on, 40255 px other than the kept picture)
    awk '/^state: loaded at frame /{ p = $7 } p != "" && /^present frame /{ seen = 1; same = $5 == p; print "the started game\047s first picture: pass " $5 ", loaded at pass " p; exit }
        END { exit !(seen && same) }' "$T/log-kept-$name-load" || { echo "$name: passes ran before the started game's first picture"; exit 1; }
    hasnt "kept-$name-load" '^state: the first picture darkened'
    python3 -I "$T/keptcheck.py" "$H/load" "$(ls "$H/states-$g"/*.zip | head -1)" ${extra:+other} || { echo "$name: the kept cursor over the dim"; exit 1; }
}
keptcheck rikwa rikwa 400 90
keptcheck ric ric 400 90
keptcheck riwc riwc 400 90
keptcheck riu riu 1400 600
# a state whose cursor is another than the running game's: saved in rikwa's MIOTLYMENU (the pointing hand), loaded
# over its start (the hourglass)
keptcheck menu rikwa 500 190 "--scene MiotlyMenu"
# the note over the cursor: a state saved with the mouse at the middle, its cursor under the note's
# box: inside the box only the note's colours (its dark box, white letters, their black shadow)
# (the pointer is over the box as it opens: "save state" pressed with the mouse, at y 344 of the pane with no slot)
savekeys="move:400,374 press:400,374 lift:400,374"
keptcheck middle rikwa 400 90 "" 395,295
savekeys=
python3 -I - "$T/kept-middle/load" "$(ls "$T/kept-middle/states-rikwa"/*.zip | head -1)" "$T" <<'EOF2' || { echo "the note under the cursor"; exit 1; }
import json, sys, zipfile
sys.path.insert(0, sys.argv[3])
from png import png, note
m = json.loads(zipfile.ZipFile(sys.argv[2]).read('state.json'))
cx, cy = m['cursorX'], m['cursorY']
_, _, load = png(sys.argv[1] + '.png')
kw, kh, kept = png(sys.argv[1] + '.kept.png')
# the cursor's solid pixels under the box: there are some, and there the box's pixels show
under = [(cx + x, cy + y) for y in range(kh) for x in range(kw) if kept(x, y)[3] == 255 and note(cx + x, cy + y)]
inside = [load(x, y)[:3] for y in range(291, 309) for x in range(331, 469)]
odd = [p for p in inside if p not in ((33, 32, 33), (255, 255, 255), (0, 0, 0))]
print('the note box over the cursor: %d solid px of the cursor under it, %d of %d px of other colours' % (len(under), len(odd), len(inside)))
assert len(under) >= 20, ('the cursor under the box', len(under))
assert not odd, odd[:5]
EOF2
# a state of before, with no cursor kept: the started game's first picture darkened with the state's cursor
H="$T/kept-riwc"
if [ -d "$H" ]; then
    python3 -I - "$(ls "$H/states-riwc"/*.zip | head -1)" "$H/states-riwc/2.zip" <<'EOF2'
import json, sys, zipfile
# (a second later than the saved one: the newest, "load state" loads it)
src = zipfile.ZipFile(sys.argv[1])
with zipfile.ZipFile(sys.argv[2], 'w', zipfile.ZIP_DEFLATED) as out:
    for n in src.namelist():
        if n in ('cursor.webp', 'screenshot.webp'): continue
        d = src.read(n)
        if n == 'state.json':
            m = json.loads(d)
            for k in ('cursorX', 'cursorY', 'cursorHotX', 'cursorHotY'): m.pop(k, None)
            m['savedAt'] = m.get('savedAt', 0) + 1
            d = json.dumps(m)
        out.writestr(n, d)
EOF2
    export BLOOMOO_LOADSHOT="$H/old"
    "$BIN" --data "$D" --save "$H/save" --game riwc --frames 400 --box-keys 60 "move:200,150 wait wait wait escape down down down down down down return" \
        2>"$T/log-kept-old" >/dev/null || { echo "the run kept-old failed"; tail -20 "$T/log-kept-old"; exit 1; }
    unset BLOOMOO_LOADSHOT
    has kept-old '^state: no cursor kept with the state'
    has kept-old '^state: no picture kept with the state'
    has kept-old '^state: the first picture darkened with the state.s cursor at '
    hasnt kept-old '^state: the kept cursor '
    [ -f "$H/old.first.png" ] || { echo "the old state: no darkened first picture"; exit 1; }
fi
echo "statebox ok"
