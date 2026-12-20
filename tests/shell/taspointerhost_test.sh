#!/bin/sh
# a tas run and the system's pointer: a playback never moves it (ric MAGIC warps it to 400,300 in a
# player's run: in a playback the warps are left out, no lock is taken, the movie in sync), and a recording held or in
# slow motion shows it as an arrow over the game (a normal speed one does not), the movie it records playing back in
# sync. sdl's dummy video (a window whose warps go nowhere) and a hidden one, dummy audio, the saves in a folder of the
# test's own. usage: taspointerhost_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/taspointerhost_test.sh BLOOMOO [PACKED_DATA]
ric MAGIC: a player's run warps the system's pointer; a movie of it played back warps nothing and locks nothing.
risp: a recording in slow motion shows the system's pointer, one at normal speed does not; both play back in sync.
exits 77 (skipped) without ric and risp packed. ctest runs it as taspointerhost.

  -h, --help  this text

example:
  sh tests/shell/taspointerhost_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
{ [ -d "$D/ric" ] && [ -d "$D/risp" ]; } || { echo "ric or risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
fail=0
# ric MAGIC: the player's run warps, the playback does not
"$BIN" --data "$D" --game ric --scene MAGIC --headless --frames 400 --events "100:move:300,300;200:move:500,400" --tas-record "$T/m.tas" \
    2>"$T/rec" >/dev/null || { echo "the ric recording failed"; tail -20 "$T/rec"; exit 1; }
SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy BLOOMOO_TRACEPOINTER=1 "$BIN" --data "$D" --game ric --scene MAGIC --frames 400 \
    --box-keys 100 "move:300,300" 2>"$T/live" >/dev/null || { echo "the ric run failed"; tail -20 "$T/live"; exit 1; }
grep -q "^pointer: host warp [0-9-]*,[0-9-]*$" "$T/live" || { echo "ric MAGIC warps nothing in a player's run: the check proves nothing"; fail=1; }
SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy BLOOMOO_TRACEPOINTER=1 "$BIN" --data "$D" --tas-play "$T/m.tas" --frames 400 \
    --box-keys 100 "move:300,300 wait move:600,100" 2>"$T/play" >/dev/null || { echo "the ric playback failed"; tail -20 "$T/play"; exit 1; }
if grep -q "^pointer: host warp [0-9-]*,[0-9-]*$" "$T/play"; then echo "the playback warped the system's pointer"; fail=1; fi
if grep -q "^pointer: lock taken" "$T/play"; then echo "the playback locked the system's pointer"; fail=1; fi
grep -q "left out (a tas playback)" "$T/play" || { echo "the game's warps not seen in the playback"; fail=1; }
grep -q "^tas: in sync, 400 passes checked$" "$T/play" || { echo "the ric playback not in sync"; grep "^tas:" "$T/play"; fail=1; }
# risp: the arrow over a recording in slow motion, none at normal speed
K="move:300,300 wait press:300,300 lift:300,300 wait move:500,200"
for x in normal:"" slow:"50:slow"; do
    n=${x%%:*}; k=${x#*:}
    BLOOMOO_HIDDENWINDOW=1 "$BIN" --data "$D" --game risp --frames 400 --box-keys 100 "$K" ${k:+--tas-keys "$k"} --tas-record "$T/$n.tas" \
        2>"$T/$n.rec" >/dev/null || { echo "the $n recording failed"; tail -20 "$T/$n.rec"; exit 1; }
    BLOOMOO_HIDDENWINDOW=1 "$BIN" --data "$D" --tas-play "$T/$n.tas" --headless 2>"$T/$n.play" >/dev/null
    grep -q "^tas: in sync, 400 passes checked$" "$T/$n.play" || { echo "the $n movie does not play back in sync"; fail=1; }
done
grep -q "the system's pointer shown for the recording held or slowed" "$T/slow.rec" || { echo "no system pointer in slow motion"; fail=1; }
grep -q "the system's pointer shown for the recording" "$T/normal.rec" && { echo "the system pointer shown at normal speed"; fail=1; }
[ $fail = 0 ] && echo "taspointerhost: ok"
exit $fail
