#!/bin/sh
# the debug overlay's right click menu (platform/debugmenu.h) on the desktop, in one process of sdl's dummy drivers:
# rikn's title, a right click with the overlay off reaches no menu; F1 three times (all + hidden), a right click at
# 400,300 opens it on ANN0_1 with "hide", the game holds (no pass while it is up), the mouse over its row lights it,
# a click picks it: the script's ANIMO^HIDE runs and the menu closes, the passes go on. a right click there again
# shows "show" (the hidden one is drawn in all + hidden), down and enter pick it, and a click away closes the third.
# usage: debugmenu_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/debugmenu_test.sh BLOOMOO [PACKED_DATA]
rikn: the debug overlay's right click menu driven by --box-keys (f1, rpress / rlift, move, press / lift, down,
return): opened on an ANIMO, hide picked by the mouse, show by the keys, a click away closes it; no pass runs while
it is up, the picture with it has its lit row on grey. sdl's dummy drivers, the saves in a folder of the test's own.
exits 77 (skipped) without rikn's packed data. ctest runs it as debugmenu.

  -h, --help  this text

example:
  sh tests/shell/debugmenu_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
if [ ! -d "$D/rikn" ]; then
    echo "no rikn packed here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home"
# a run that would write the user's application data stops instead (saveroot_test.sh)
export BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home" "$T/save"
# frame 394 a right click with the overlay off; 400..402 F1 three times; 404 the menu opens; 406 the mouse over its
# row (the shot at 410 has it lit)
"$BIN" --data "$D" --save "$T/save" --game rikn --frames 470 --shot 410 "$T/lit.png" \
    --box-keys 394 "rpress:400,300 rlift:400,300 wait wait wait wait wait f1 f1 f1 wait rpress:400,300 rlift:400,300 wait move:405,306 wait wait wait wait wait wait wait wait press:405,306 lift:405,306 wait wait wait wait rpress:400,300 rlift:400,300 wait down wait return wait wait wait rpress:400,300 rlift:400,300 wait press:10,10 wait wait" \
    2>"$T/log" >/dev/null || { echo "the run failed"; tail -20 "$T/log"; exit 1; }
python3 -I - "$T/log" "$T/lit.png" <<'EOF2'
import re, struct, sys, zlib
lines = [l.rstrip('\n') for l in open(sys.argv[1], encoding='latin-1') if l.startswith('debug menu: ')]
print('\n'.join(lines))
def fail(why):
    print('FAILED: ' + why)
    sys.exit(1)
opens = [l for l in lines if ' at 400,300 on ' in l]
if len(opens) != 3:
    fail('three opens wanted (the one with the overlay off none), got %d' % len(opens))
if not opens[0].endswith('on ANN0_1: hide') or not opens[1].endswith('on ANN0_1: show') or not opens[2].endswith('on ANN0_1: hide'):
    fail('the opens: %s' % opens)
passes = [(m.group(1), int(m.group(2))) for m in (re.match(r'debug menu: (open|closed) at pass (\d+)', l) for l in lines) if m]
if [p[0] for p in passes] != ['open', 'closed'] * 3:
    fail('open and close in turn: %s' % passes)
for i in range(0, 6, 2):
    if passes[i][1] != passes[i + 1][1]:
        fail('a pass ran while the menu was up: %s' % (passes[i:i + 2],))
for i in range(1, 5, 2):
    if passes[i + 1][1] <= passes[i][1]:
        fail('no pass after the close: %s' % (passes[i:i + 2],))
if 'debug menu: hide ANN0_1, visible 0' not in lines or 'debug menu: show ANN0_1, visible 1' not in lines:
    fail('hide and show not run')
if lines.index('debug menu: lit 0') > lines.index('debug menu: hide ANN0_1, visible 0'):
    fail('the row was not lit by the mouse before the click')
# the shot: the lit row's margin (401,301) is #aaaaaa at 80% over the box's 70% black, a light grey
data = open(sys.argv[2], 'rb').read()
pos, idat, w, h = 8, b'', 0, 0
while pos < len(data):
    n, kind = struct.unpack('>I4s', data[pos:pos + 8])
    body = data[pos + 8:pos + 8 + n]
    if kind == b'IHDR':
        w, h, depth, colour = struct.unpack('>IIBB', body[:10])
        assert depth == 8 and colour in (2, 6), (depth, colour)
        bpp = 4 if colour == 6 else 3
    elif kind == b'IDAT':
        idat += body
    pos += 12 + n
raw = zlib.decompress(idat)
stride = w * bpp
rows, prev, at = [], bytearray(stride), 0
for y in range(h):
    f = raw[at]
    line = bytearray(raw[at + 1:at + 1 + stride])
    at += 1 + stride
    for i in range(stride):
        a = line[i - bpp] if i >= bpp else 0
        b = prev[i]
        c = prev[i - bpp] if i >= bpp else 0
        if f == 1: line[i] = (line[i] + a) & 255
        elif f == 2: line[i] = (line[i] + b) & 255
        elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
        elif f == 4:
            p = a + b - c
            pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
            line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
    rows.append(line)
    prev = line
px = rows[301][401 * bpp:401 * bpp + 3]
print('lit row at 401,301: %s' % list(px))
if not all(128 <= v <= 160 for v in px) or max(px) - min(px) > 12:
    fail('the lit row is no #aaaaaa over the dark box: %s' % list(px))
EOF2
