#!/bin/sh
# seeks reuse the ring's points: a seek's
# own passes make points as they go (one every 300 passes, every 30 near its target), they stay across the game's
# starts again (relaunches, loads) and the ring's bound, and a seek after the first starts from the nearest point
# before its target, never from the movie's start. usage: tasreseek_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasreseek_test.sh BLOOMOO [PACKED_DATA]
the risp route (tests/data/risp_15posag.tas, 24493 passes, four relaunches) played headless: a seek from the start
to 20000, then back to 3000, forward to 20000, back to 7000 and 6000 (over relaunches), forward to 23000 (over one):
after the first, none starts from the movie's start, each from a point within 300 passes before its target (23000
from the furthest one, about 20000), and the ring keeps a point for every 300 passes it went through. sdl's dummy drivers, the saves in a folder of the test's own.
exits 77 (skipped) without risp packed. ctest runs it as tasreseek.

  -h, --help  this text

example:
  sh tests/shell/tasreseek_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
SRC=$(cd "$(dirname "$0")/../data" && pwd)
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
"$BIN" --data "$D" --headless --tas-play "$SRC/risp_15posag.tas" --tas-no-verify \
    --tas-keys "5:seek:20000;20000:seek:3000;3000:seek:20000;20000:seek:7000;7000:seek:6000;6000:seek:23000;23001:quit" \
    2>"$T/log" >/dev/null || { echo "the playback failed"; tail -20 "$T/log"; exit 1; }
python3 -I - "$T/log" <<'PY'
import re, sys
t = open(sys.argv[1], encoding='latin-1').read()
asked = [(int(a), int(b), w, int(p), int(n)) for a, b, w, p, n in
         re.findall(r'^tas: seeking (\d+) -> (\d+) from (\S+(?: \S+)?) (\d+) \(ring (\d+) points', t, re.M)]
landed = [int(b) for a, b in re.findall(r'^tas: seek (\d+) -> (\d+) took', t, re.M)]
print('\n'.join('seek %d -> %d from %s %d (ring %d points)' % s for s in asked))
bad = []
if [s[1] for s in asked] != [20000, 3000, 20000, 7000, 6000, 23000]:
    bad.append('the seeks asked: %s' % [s[1] for s in asked])
if landed != [20000, 3000, 20000, 7000, 6000, 23000]:
    bad.append('the seeks landed: %s' % landed)
# (where no pass beyond 20000 was run yet, the furthest point is the nearest: 23000 from about 20000)
far = 20000
for a, b, w, p, n in asked[1:]:
    near = min(b, far) - 300
    if w == 'the start':
        bad.append('%d -> %d from the movie\'s start' % (a, b))
    elif not (near <= p <= b) and not (w == 'here' and b > a and b - a <= 300):
        bad.append('%d -> %d from %s %d, not the nearest point before it' % (a, b, w, p))
if len(asked) > 1 and asked[1][4] < 20000 // 300:
    bad.append('the ring after the first seek: %d points, fewer than one every 300 passes' % asked[1][4])
if bad:
    print('failed: ' + '; '.join(bad))
    sys.exit(1)
print('tasreseek: ok')
PY
