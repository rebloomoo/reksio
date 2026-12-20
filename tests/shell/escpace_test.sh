#!/bin/sh
# the game options box's frames on the desktop (launcher.h loopSleepMs): the box up paces at the screen's rate, not
# at the background's ten a second (the 100 ms sleep of an
# inactive window ran after the box's 8 ms). ric: escape opens the box, 60 frames go by over it, escape closes it;
# the frame log's gaps (BLOOMOO_FRAMELOG) of the frames with the box up (BLOOMOO_TRACEPRESENT).
# usage: escpace_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/escpace_test.sh BLOOMOO [PACKED_DATA]
ric: escape opens the game options box, 60 frames go by over it, escape closes it. the frames with the box up
come no slower than 50 ms apart (median); the background's 100 ms sleep is not run under the box. sdl's dummy
drivers, the saves in a folder of the test's own. exits 77 (skipped) without ric's packed data or the launcher's
files. ctest runs it as escpace.

  -h, --help  this text

example:
  sh tests/shell/escpace_test.sh build/mac/bloomoo build/mac/data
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
W=""
i=0
while [ $i -lt 60 ]; do W="$W wait"; i=$((i + 1)); done
BLOOMOO_TRACEPRESENT=1 BLOOMOO_FRAMELOG="$T/frames" "$BIN" --data "$D" --save "$T/save" --game ric --frames 480 \
    --box-keys 400 "escape$W escape wait" 2>"$T/log" >/dev/null || { echo "the run failed"; tail -20 "$T/log"; exit 1; }
python3 -I - "$T/log" "$T/frames" <<'EOF2'
import re, sys
box = {}
for l in open(sys.argv[1], encoding='latin-1'):
    m = re.match(r'present frame (\d+) .* box (\d)', l)
    if m:
        box[int(m.group(1))] = int(m.group(2))
gaps = []
for l in open(sys.argv[2]):
    p = l.split()
    if box.get(int(p[0])) == 1:
        gaps.append(float(p[p.index('gap') + 1]))
assert len(gaps) >= 40, 'too few pictures with the box up: %d' % len(gaps)
gaps.sort()
median = gaps[len(gaps) // 2]
print('box up: %d frames, median gap %.2f ms' % (len(gaps), median))
assert median < 50, 'the box up runs at %.2f ms a frame' % median
EOF2
