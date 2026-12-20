#!/bin/sh
# a tas playback's cursor after a seek:
# the game's cursor drawn at the movie's mouse in the first picture after the landing, no host mouse moved.
# usage: tascursor_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tascursor_test.sh BLOOMOO [PACKED_DATA]
each packed game: a movie of 1000 passes recorded headless (the mouse to 300,300, then 500,200), played in a hidden
window with a seek to pass 900; the picture shown after the landing (BLOOMOO_TAS_SHOT) has the game's cursor at
500,200: it differs from the same picture without the cursor there and nowhere else. the window never has the host's
mouse. sdl's dummy audio, the saves in a folder of the test's own. exits 77 (skipped) without a packed game. ctest
runs it as tascursor.

  -h, --help  this text

example:
  sh tests/shell/tascursor_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy BLOOMOO_HIDDENWINDOW=1 TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
n=0
fail=0
for g in rikn rikwa riwc ric riu risp; do
    [ -d "$D/$g" ] || continue
    n=$((n + 1))
    mkdir -p "$T/$g"
    SDL_VIDEODRIVER=dummy "$BIN" --data "$D" --game $g --headless --frames 1000 --events "100:move:300,300;700:move:500,200" \
        --tas-record "$T/$g/m.tas" 2>"$T/$g/rec" >/dev/null || { echo "$g: the recording failed"; fail=1; continue; }
    BLOOMOO_TAS_SHOT="$T/$g/shot" "$BIN" --data "$D" --tas-play "$T/$g/m.tas" --tas-no-verify --speed 20 \
        --tas-keys "5:seek:900;960:quit" 2>"$T/$g/play" >/dev/null || { echo "$g: the playback failed"; tail -5 "$T/$g/play"; fail=1; continue; }
    python3 -I - "$T/$g" $g <<'PY' || fail=1
import os, re, struct, sys, zlib
d, g = sys.argv[1], sys.argv[2]
def png(p):
    b = open(p, 'rb').read()
    i, w, h, ct, idat = 8, 0, 0, 6, b''
    while i < len(b):
        n, t = struct.unpack('>I4s', b[i:i + 8])
        c = b[i + 8:i + 8 + n]
        if t == b'IHDR':
            w, h = struct.unpack('>II', c[:8])
            ct = c[9]
        if t == b'IDAT':
            idat += c
        i += 12 + n
    raw, bpp = zlib.decompress(idat), 4 if ct == 6 else 3
    st, prev, rows = w * bpp, bytearray(w * bpp), []
    for y in range(h):
        f, line = raw[y * (st + 1)], bytearray(raw[y * (st + 1) + 1:(y + 1) * (st + 1)])
        for x in range(st):
            a = line[x - bpp] if x >= bpp else 0
            up = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1: line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + up) & 255
            elif f == 3: line[x] = (line[x] + (a + up) // 2) & 255
            elif f == 4:
                p = a + up - c
                pa, pb, pc = abs(p - a), abs(p - up), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else up if pb <= pc else c)) & 255
        rows.append(bytes(line))
        prev = line
    return w, h, bpp, rows
log = open(os.path.join(d, 'play'), encoding='latin-1').read()
m = re.search(r'^tas: shot (\S+), the game\'s mouse (\d+),(\d+), cursor shape (-?\d+) shown (\d)', log, re.M)
if not m:
    print(g + ': no shot after the seek')
    sys.exit(1)
mx, my, shown = int(m.group(2)), int(m.group(3)), m.group(5) == '1'
w, h, bpp, s = png(m.group(1) + '.png')
_, _, _, u = png(m.group(1) + '.under.png')
xs, ys = [], []
for y in range(h):
    if s[y] != u[y]:
        for x in range(w):
            if s[y][x * bpp:x * bpp + 3] != u[y][x * bpp:x * bpp + 3]:
                xs.append(x)
                ys.append(y)
if (mx, my) != (500, 200):
    print(g + ': the game\'s mouse %d,%d, not the movie\'s 500,200' % (mx, my))
    sys.exit(1)
if not shown:
    # the game hides its cursor there (its own hand drawn in its picture, or none): nothing drawn over it
    ok = not xs
    print(g + ': the game\'s cursor hidden by the game there, nothing drawn over the picture' + ('' if ok else ': but %d pixels differ' % len(xs)))
    sys.exit(0 if ok else 1)
ok = xs and min(xs) >= mx - 40 and max(xs) <= mx + 64 and min(ys) >= my - 40 and max(ys) <= my + 64
print(g + ': cursor %d pixels at %s, the mouse %d,%d' % (len(xs), (min(xs), min(ys), max(xs), max(ys)) if xs else None, mx, my))
sys.exit(0 if ok else 1)
PY
done
[ $n -gt 0 ] || { echo "no game packed here, skipped"; exit 77; }
[ $fail = 0 ] && echo "tascursor: ok"
exit $fail
