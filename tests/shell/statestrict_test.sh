#!/bin/sh
# a save state of strict risp (the refresh regions: the picture is game state) loads with the picture the straight run
# has: the state holds the screen and the background's rects (gfx/canvas_state.cpp, GFX version 2). a run saves at
# frame 600, another loads it; their shots at 900 and 1200 are the straight run's. usage: statestrict_test.sh
# <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/statestrict_test.sh BLOOMOO [PACKED_DATA]
risp in strict mode, headless, scripted clicks: a straight run with a shot every 300 frames, a run that saves a
state at frame 600 and one that starts from it; the loaded run's shots must be the straight run's. sdl's dummy
audio, the saves in a folder of the test's own. exits 77 (skipped) without risp packed. ctest runs it as
statestrict.

  -h, --help  this text

example:
  sh tests/shell/statestrict_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/risp" ] || { echo "risp not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T" BLOOMOO_STRICT=1
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home" "$T/a" "$T/c" "$T/keep"
EV=""
for k in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
    f=$((200 + k * 60)); EV="$EV;$f:move:$((60 + k * 23 % 700)),$((60 + k * 37 % 480));$((f + 8)):down;$((f + 14)):up"
done
EV=${EV#;}
"$BIN" --data "$D" --game risp --headless --frames 1201 --events "$EV" --save "$T/sa" --shotevery 300 "$T/a" 2>"$T/a.err" >/dev/null ||
    { echo "the straight run failed"; tail -20 "$T/a.err"; exit 1; }
"$BIN" --data "$D" --game risp --headless --frames 601 --events "$EV" --save "$T/sb" --state-save "$T/s.zip" --at-frame 600 \
    --state-keep-saves "$T/keep" 2>"$T/b.err" >/dev/null || { echo "the saving run failed"; tail -20 "$T/b.err"; exit 1; }
grep -q "state: saved at frame 600" "$T/b.err" || { echo "no state saved at frame 600"; tail -20 "$T/b.err"; exit 1; }
cp -R "$T/keep" "$T/sc"
"$BIN" --data "$D" --game risp --headless --frames 1201 --events "$EV" --save "$T/sc" --state-load "$T/s.zip" --shotevery 300 "$T/c" \
    2>"$T/c.err" >/dev/null || { echo "the loading run failed"; tail -20 "$T/c.err"; exit 1; }
fail=0
for f in 900 1200; do
    [ -f "$T/c/$f.png" ] || { echo "no shot $f after the load"; fail=1; continue; }
    cmp -s "$T/a/$f.png" "$T/c/$f.png" || { echo "frame $f after the load is not the straight run's"; fail=1; }
done
[ $fail = 0 ] && echo "statestrict: ok"
exit $fail
