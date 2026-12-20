#!/bin/sh
# a tas run's sound over seeks, rewinds and a pause:
# the mixer's voices (each one's sound, place, step, loop, volume, pan) after a seek or a rewind
# are a straight run's at that pass; a pause holds them where they are. usage: tasaudio_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasaudio_test.sh BLOOMOO [PACKED_DATA]
each packed game: a movie of 1500 passes recorded headless (a few clicks), played headless with a mixer the passes
move (BLOOMOO_TAS_AUDIO): the voices at pass 1400 after a seek from pass 5 and at 1010 after a rewind from 1450 are
those of a straight run at that pass ("tas audio" lines). then one game played in a hidden window with sdl's dummy
audio device, paused at pass 400 for two seconds (BLOOMOO_TAS_PAUSE_QUIT_MS): the voices did not move. the saves in
a folder of the test's own. exits 77 (skipped) without a packed game. ctest runs it as tasaudio.

  -h, --help  this text

example:
  sh tests/shell/tasaudio_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
n=0
fail=0
last=
voices() { grep "^tas audio $2: voice" "$1" | sed 's/^tas audio [-0-9]*: //'; }
for g in rikn rikwa riwc ric riu risp; do
    [ -d "$D/$g" ] || continue
    n=$((n + 1))
    last=$g
    mkdir -p "$T/$g"
    run() { SDL_VIDEODRIVER=dummy BLOOMOO_TAS_AUDIO=1 "$BIN" --data "$D" --headless "$@"; }
    run --game $g --frames 1500 --events "200:move:400,300;300:down;306:up;700:move:300,200;800:down;806:up;1200:down;1206:up" \
        --tas-record "$T/$g/m.tas" 2>"$T/$g/rec" >/dev/null || { echo "$g: the recording failed"; fail=1; continue; }
    run --tas-play "$T/$g/m.tas" --tas-no-verify --tas-keys "1010:audio;1400:audio;1401:quit" 2>"$T/$g/straight" >/dev/null
    run --tas-play "$T/$g/m.tas" --tas-no-verify --tas-keys "5:seek:1400;1401:quit" 2>"$T/$g/fwd" >/dev/null
    run --tas-play "$T/$g/m.tas" --tas-no-verify --tas-keys "1450:seek:1010;1460:quit" 2>"$T/$g/back" >/dev/null
    for c in "fwd 1400" "back 1010"; do
        set -- $c
        voices "$T/$g/straight" $2 > "$T/$g/want"
        voices "$T/$g/$1" $2 > "$T/$g/got"
        if ! grep -q "^tas: seek .* -> $2 " "$T/$g/$1"; then
            echo "$g: the $1 seek did not land at $2"
            fail=1
        elif ! cmp -s "$T/$g/want" "$T/$g/got"; then
            echo "$g: the voices after the $1 seek to $2 are not the straight run's:"
            diff "$T/$g/want" "$T/$g/got" | head -10
            fail=1
        else
            echo "$g: $1 seek to $2: $(wc -l < "$T/$g/got" | tr -d ' ') voices, the straight run's"
        fi
    done
done
[ $n -gt 0 ] || { echo "no game packed here, skipped"; exit 77; }
# a pause holds the voices (a real time mixer: sdl's dummy device pulls as a sound card does)
g=$last
BLOOMOO_HIDDENWINDOW=1 BLOOMOO_TAS_AUDIO=1 BLOOMOO_TAS_PAUSE_QUIT_MS=2000 "$BIN" --data "$D" --tas-play "$T/$g/m.tas" --tas-no-verify \
    --tas-keys "400:pause;400:audio" 2>"$T/pause" >/dev/null
voices "$T/pause" 400 > "$T/p1"
voices "$T/pause" -1 > "$T/p2"
if [ ! -s "$T/p2" ] && [ ! -s "$T/p1" ] && grep -q "^tas audio -1: next" "$T/pause"; then
    echo "$g: no voice at pass 400 to hold"
elif ! grep -q "^tas audio -1: .*held 1" "$T/pause" || ! cmp -s "$T/p1" "$T/p2"; then
    echo "$g: the pause did not hold the voices:"
    diff "$T/p1" "$T/p2" | head
    fail=1
else
    echo "$g: paused two seconds at pass 400: $(wc -l < "$T/p2" | tr -d ' ') voices held where they were"
fi
[ $fail = 0 ] && echo "tasaudio: ok"
exit $fail
