#!/bin/sh
# a tas seek lands bit for bit where a straight playback is: a strict risp movie (the refresh
# regions keep the picture as state) recorded headless, then played in a hidden window with a seek forward and one back
# (a point of the ring, the game started again from it) and F9's way back: the check lines after each landing (the
# picture's hash, the state hash every 60th pass) the recording's. usage: tasseek_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasseek_test.sh BLOOMOO [PACKED_DATA]
a risp movie in strict mode, recorded headless; played with seeks forward and back and a rewind: the passes after
each landing the same as the recording's. sdl's dummy audio, a hidden window, the saves in a folder of the test's own.
exits 77 (skipped) without risp packed. ctest runs it as tasseek.

  -h, --help  this text

example:
  sh tests/shell/tasseek_test.sh build/mac/bloomoo build/mac/data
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
EV=""
for k in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29; do
    f=$((200 + k * 60)); EV="$EV;$f:move:$((60 + k * 23 % 700)),$((60 + k * 37 % 480));$((f + 8)):down;$((f + 14)):up"
done
BLOOMOO_STRICT=1 "$BIN" --data "$D" --game risp --headless --frames 2400 --events "${EV#;}" --tas-record "$T/m.tas" 2>"$T/rec" >/dev/null ||
    { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
fail=0
run() {
    "$BIN" --data "$D" --tas-play "$T/m.tas" --tas-no-verify --tas-keys "$2" --frames 99999 --tas-verify-out "$T/$1.v" $4 2>"$T/$1" >/dev/null ||
        { echo "the run $1 failed"; tail -20 "$T/$1"; exit 1; }
    python3 -I - "$T/$1.v" "$T/m.tas.verify" "$3" "$1" <<'PY' || fail=1
import sys
got = open(sys.argv[1]).read().split('\n'); want = open(sys.argv[2]).read().split('\n'); a = int(sys.argv[3])
n = 0
for i in range(a, a + 200):
    if i >= len(got) or not got[i]: continue
    n += 1
    if got[i] != want[i]:
        print('%s: pass %d after the seek\n  got  %s\n  want %s' % (sys.argv[4], i, got[i], want[i])); sys.exit(1)
if n < 150: print('%s: only %d passes checked after %d' % (sys.argv[4], n, a)); sys.exit(1)
PY
}
run forward "10:seek:1800;2000:quit" 1800
run back "10:seek:1800;1900:seek:777;977:quit" 777
run rewind "1500:back5;1700:quit" 1200 "--speed 20"
[ $fail = 0 ] && echo "tasseek: ok"
exit $fail
