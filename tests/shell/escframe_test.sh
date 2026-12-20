#!/bin/sh
# the game options box closing on the desktop (gamebox.h, platform/mousekeep.h): the first picture without the box
# has the game's own cursor at the pointer already.
# ric draws its cursor itself (G_CURSOR, from MOUSE ONMOVE in a pass): the
# pointer put at 100,100, escape opens the box, the pointer put at 700,500 over it, escape closes it; a line per
# picture shown (BLOOMOO_TRACEPRESENT). usage: escframe_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/escframe_test.sh BLOOMOO [PACKED_DATA]
ric: the pointer at 100,100, escape opens the game options box, the pointer at 700,500 over it, escape closes it.
every picture shown after the close has the game's mouse at 700,500 and its own cursor (Canvas::handBox) where it
stays: none at the place before the box, none without it. sdl's dummy drivers, the saves in a folder of the test's
own. exits 77 (skipped) without ric's packed data or the launcher's files. ctest runs it as escframe.

  -h, --help  this text

example:
  sh tests/shell/escframe_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
if [ ! -f "$D/launcher/index.txt" ] || [ ! -d "$D/ric" ]; then
    echo "no ric or launcher packed here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini"
# a run that would write the user's application data stops instead (saveroot_test.sh)
export BLOOMOO_NOPREF=1
mkdir -p "$T/save"
BLOOMOO_TRACEPRESENT=1 "$BIN" --data "$D" --save "$T/save" --game ric --frames 520 \
    --box-keys 400 "warp:100,100 wait wait wait wait escape wait wait warp:700,500 wait wait escape wait wait wait wait wait wait" \
    2>"$T/log" >/dev/null || { echo "the run failed"; tail -20 "$T/log"; exit 1; }
python3 -I - "$T/log" <<'EOF2'
import re, sys
rows = []
for l in open(sys.argv[1], encoding='latin-1'):
    m = re.match(r'present frame (\d+) pass (\d+) mouse (-?\d+),(-?\d+) hand (-?\d+),(-?\d+) box (\d)', l)
    if m:
        rows.append(tuple(int(x) for x in m.groups()))
opened = [i for i, r in enumerate(rows) if r[6] == 1]
assert opened, 'the box never came up'
before = rows[opened[0] - 1]
after = [r for r in rows[opened[-1] + 1:]]
assert len(after) >= 3, 'too few pictures after the box: %d' % len(after)
print('before the box: mouse %d,%d hand %d,%d' % (before[2], before[3], before[4], before[5]))
for r in after[:4]:
    print('after: frame %d pass %d mouse %d,%d hand %d,%d' % r[:6])
first, last = after[0], after[-1]
assert (first[2], first[3]) == (700, 500), "the first picture after the close: the game's mouse at %d,%d" % first[2:4]
assert last[4] != -1, 'no cursor of the game drawn'
assert (first[4], first[5]) == (last[4], last[5]), \
    "the first picture after the close has the game's cursor at %d,%d, it settles at %d,%d" % (first[4], first[5], last[4], last[5])
assert (first[4], first[5]) != (before[4], before[5]), "the game's cursor stayed where it was before the box"
EOF2
