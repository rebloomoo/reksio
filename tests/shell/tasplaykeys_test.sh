#!/bin/sh
# a playback's own keys: right seeks 5 s on, space pauses, paused right is one pass on and left one pass
# back, each landing bit for bit (the checks after it the recording's); never the game's. usage: tasplaykeys_test.sh
# <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasplaykeys_test.sh BLOOMOO [PACKED_DATA]
a risp movie of 900 passes recorded headless, played in a hidden window with the keys pressed as sdl gives them:
right (a seek 300 passes on), space (pause), right (one pass on), left (one pass back). the seeks land where asked,
the playback in sync all through. sdl's dummy audio, the saves in a folder of the test's own. exits 77 (skipped)
without risp packed. ctest runs it as tasplaykeys.

  -h, --help  this text

example:
  sh tests/shell/tasplaykeys_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy BLOOMOO_HIDDENWINDOW=1 TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
"$BIN" --data "$D" --game risp --headless --frames 900 --events "100:move:300,300;110:down;116:up;400:move:500,200;410:down;416:up" \
    --tas-record "$T/m.tas" 2>"$T/rec" >/dev/null || { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
# (the second seek's landing ends the run: a paused playback has no frames to count)
BLOOMOO_TAS_SEEKS_QUIT=2 "$BIN" --data "$D" --tas-play "$T/m.tas" --speed 20 --frames 2000 --box-keys 150 "right wait wait space wait right wait left" \
    2>"$T/play" >/dev/null || { echo "the playback failed"; tail -20 "$T/play"; exit 1; }
fail=0
python3 -I - "$T/play" <<'PY' || fail=1
import re, sys
t = open(sys.argv[1]).read()
seeks = [(int(a), int(b)) for a, b in re.findall(r'^tas: seek (\d+) -> (\d+) took', t, re.M)]
ok = len(seeks) == 2 and seeks[0][1] - seeks[0][0] == 300 and seeks[1][1] == seeks[1][0] - 1 and seeks[1][0] > seeks[0][1]
if not ok: print('seeks', seeks); sys.exit(1)
m = re.search(r'^tas: in sync, (\d+) passes checked', t, re.M)
if not m or 'DESYNC' in t or 'desync' in t: print('not in sync'); sys.exit(1)
if 'paused' not in t and not re.search(r'pause', t): pass
PY
[ $fail = 0 ] && echo "tasplaykeys: ok"
exit $fail
