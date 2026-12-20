#!/bin/sh
# a movie's playback keeps its frames: the ring's points are packed on the
# packer's thread, not on the frame, and a seek back loads one still raw or packed to the straight playback's game.
# usage: tasperf_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasperf_test.sh BLOOMOO [PACKED_DATA]
each packed game from power-on: a movie of 1500 passes recorded headless, then played headless with BLOOMOO_TAS_PROF=1
and its checks written (--tas-verify-out):
  - most of the ring's points (one every 30 passes) were packed off the frame, and their time on the frame is under
    25 ms on average (a deflate on the frame took 20 to 90 ms a point)
  - a seek back to the point just taken (1201 to 1200: its packing may be under way, the point raw) and one far back
    (1400 to 900: packed) play on with the straight playback's checks, their pictures too
sdl's dummy drivers, the saves in a folder of the test's own. exits 77 (skipped) without a packed game. ctest runs it
as tasperf.

  -h, --help  this text

example:
  sh tests/shell/tasperf_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
export BLOOMOO_TAS_KEYFRAMES=0
mkdir -p "$T/saves" "$T/home"
run() { "$BIN" --data "$D" --headless "$@"; }
EV="200:move:400,300;300:down;306:up;700:move:300,200;800:down;806:up;1200:down;1206:up"
n=0
fail=0
for g in rikn rikwa riwc ric riu risp; do
    [ -d "$D/$g" ] || continue
    n=$((n + 1))
    W="$T/$g"
    mkdir -p "$W"
    run --game $g --frames 1500 --events "$EV" --tas-record "$W/m.tas" 2>"$W/rec" >/dev/null ||
        { echo "$g: the recording failed"; tail -5 "$W/rec"; fail=1; continue; }
    BLOOMOO_TAS_PROF=1 run --tas-play "$W/m.tas" --tas-no-verify --tas-verify-out "$W/straight.chk" 2>"$W/play" >/dev/null ||
        { echo "$g: the playback failed"; tail -5 "$W/play"; fail=1; continue; }
    prof=$(grep '^tas prof: ' "$W/play")
    # "N ring points, mean M ms" (off the frame) and "K packed on the frame"
    later=$(echo "$prof" | sed -n 's/.*; \([0-9]*\) ring points, mean \([0-9.]*\) ms.*/\1/p')
    mean=$(echo "$prof" | sed -n 's/.*; \([0-9]*\) ring points, mean \([0-9.]*\) ms.*/\2/p')
    inline=$(echo "$prof" | sed -n 's/.*; \([0-9]*\) packed on the frame.*/\1/p')
    if [ -z "$later" ] || [ -z "$inline" ]; then
        echo "$g: no tas prof line"
        fail=1
        continue
    fi
    if [ "$later" -le "$inline" ]; then
        echo "$g: $later points packed off the frame, $inline on it"
        fail=1
    elif ! awk -v m="$mean" 'BEGIN { exit !(m < 25) }'; then
        echo "$g: a point's time on the frame is $mean ms on average"
        fail=1
    fi
    for k in "near 1201 1200" "far 1400 900"; do
        set -- $k
        run --tas-play "$W/m.tas" --tas-verify "$W/straight.chk" --tas-keys "$2:seek:$3;1450:quit" 2>"$W/$1" >/dev/null
        if ! grep -q "^tas: seek .* -> $3 " "$W/$1"; then
            echo "$g: the $1 seek did not land at $3"
            fail=1
        elif grep -q '^tas: desync\|^tas: screen differs' "$W/$1"; then
            echo "$g: the $1 seek to $3 is not the straight playback's:"
            grep -A2 '^tas: desync\|^tas: screen differs' "$W/$1" | head -3
            fail=1
        fi
    done
    echo "$g: $later points off the frame (mean $mean ms on it), $inline on it; seeks back in sync"
done
[ $n -gt 0 ] || { echo "no game packed here, skipped"; exit 77; }
[ $fail = 0 ] && echo "tasperf: ok"
exit $fail
