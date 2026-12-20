#!/bin/sh
# a tas playback shows the system's pointer (the seek bar and the menus are pointed at with it) and hears nothing of the
# live mouse: a short risp movie recorded headless, played in a hidden window with the mouse moved and clicked over it
# (the box keys' move / press / lift), every pass's check as the recording's. usage: taspointer_test.sh <bloomoo> <data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/taspointer_test.sh BLOOMOO [PACKED_DATA]
a tas playback in a hidden window: the system's pointer shown for it, the live mouse moved and clicked over it heard by
nobody (the checks the same as the recording's). sdl's dummy audio, the saves in a folder of the test's own. exits 77
(skipped) without risp packed. ctest runs it as taspointer.

  -h, --help  this text

example:
  sh tests/shell/taspointer_test.sh build/mac/bloomoo build/mac/data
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
"$BIN" --data "$D" --game risp --headless --frames 400 --events "100:move:300,300;110:down;116:up;200:move:500,200" --tas-record "$T/m.tas" 2>"$T/rec" >/dev/null ||
    { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
"$BIN" --data "$D" --tas-play "$T/m.tas" --speed 20 --frames 400 \
    --box-keys 50 "move:100,100 wait press:100,100 lift:100,100 wait move:700,500 wait rpress:400,300 rlift:400,300" 2>"$T/play" >/dev/null ||
    { echo "the playback failed"; tail -20 "$T/play"; exit 1; }
fail=0
grep -q "^tas: the system's pointer shown for the playback$" "$T/play" || { echo "no system pointer for the playback"; fail=1; }
grep -q "^tas: in sync, 40[0-9] passes checked$" "$T/play" || { echo "the live mouse reached the game:"; grep "tas:" "$T/play"; fail=1; }
[ $fail = 0 ] && echo "taspointer: ok"
exit $fail
