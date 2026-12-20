#!/bin/sh
# the music and the sounds after a tas seek that starts from a keyframe:
# a keyframe made by a headless run (a bake, a recording) holds the pass's voices, so a game loaded from
# it has the music a straight playback has there. usage: tasseekmusic_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasseekmusic_test.sh BLOOMOO [PACKED_DATA]
riu's dig level (S44_511_PODKOP, its music kuran.wav started by the scene) and each packed game from power-on: a
movie of 1500 passes recorded headless without keyframes, then baked (--tas-bake) with a keyframe every 600 passes,
as the route movies are. played headless with BLOOMOO_TAS_AUDIO:
  - a fresh load's seek to 750 (from keyframe 600) and to 1300 (from keyframe 1200), and a seek back from 1400 to
    900 (from the ring's point): at each landing the music (its name, file, playing, loop, volume, pan, rate,
    voice, reader) and every voice (id, sound, place, step, loop, volume, pan) are a straight playback's at that
    pass, line for line
  - the dig level's straight playback has its music's voice at each of these passes (the check is not empty)
sdl's dummy drivers, the saves in a folder of the test's own. exits 77 (skipped) without a packed game. ctest runs it
as tasseekmusic.

  -h, --help  this text

example:
  sh tests/shell/tasseekmusic_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
export BLOOMOO_TAS_KEYFRAME_EVERY=600
mkdir -p "$T/saves" "$T/home"
run() { "$BIN" --data "$D" --headless "$@"; }
# a landing's lines without what a seek changes by itself (the frames mixed so far, the hold)
at() { grep "^tas audio $2: " "$1" | sed 's/ mixed [0-9]*//; s/ held [01]//; s/ manual [01]//'; }
EV="200:move:400,300;300:down;306:up;700:move:300,200;800:down;806:up;1200:down;1206:up"
n=0
fail=0
# name, then the recording's start
for c in "podkop --game riu --scene S44_511_PODKOP" "rikn --game rikn" "rikwa --game rikwa" "riwc --game riwc" "ric --game ric" \
         "riu --game riu" "risp --game risp"; do
    set -- $c
    name=$1
    shift
    [ -d "$D/$2" ] || continue
    n=$((n + 1))
    W="$T/$name"
    mkdir -p "$W"
    # (in a subshell: sh keeps an assignment before a function's call after it)
    (export BLOOMOO_TAS_KEYFRAMES=0; run "$@" --frames 1500 --events "$EV" --tas-record "$W/rec.tas" 2>"$W/rec" >/dev/null) ||
        { echo "$name: the recording failed"; tail -5 "$W/rec"; fail=1; continue; }
    run --tas-play "$W/rec.tas" --tas-no-verify --tas-bake "$W/m.tas" 2>"$W/bake" >/dev/null ||
        { echo "$name: the bake failed"; tail -5 "$W/bake"; fail=1; continue; }
    if [ "$(grep -c '^keyframe ' "$W/m.tas")" != 2 ]; then
        echo "$name: the baked movie has not its two keyframes"
        fail=1
        continue
    fi
    (
        export BLOOMOO_TAS_AUDIO=1
        run --tas-play "$W/m.tas" --tas-no-verify --tas-keys "750:audio;900:audio;1300:audio;1301:quit" 2>"$W/straight" >/dev/null
        run --tas-play "$W/m.tas" --tas-no-verify --tas-keys "5:seek:750;752:quit" 2>"$W/in" >/dev/null
        run --tas-play "$W/m.tas" --tas-no-verify --tas-keys "5:seek:1300;1302:quit" 2>"$W/far" >/dev/null
        run --tas-play "$W/m.tas" --tas-no-verify --tas-keys "1400:seek:900;1410:quit" 2>"$W/back" >/dev/null
    )
    for k in "in 750 600" "far 1300 1200" "back 900 -"; do
        set -- $k
        at "$W/straight" $2 > "$W/want"
        at "$W/$1" $2 > "$W/got"
        if ! grep -q "^tas: seek .* -> $2 " "$W/$1"; then
            echo "$name: the $1 seek did not land at $2"
            fail=1
        elif [ $3 != - ] && ! grep -q "^tas: seeking .* from keyframe $3 " "$W/$1"; then
            echo "$name: the $1 seek to $2 did not start from keyframe $3"
            fail=1
        elif [ ! -s "$W/want" ] || ! cmp -s "$W/want" "$W/got"; then
            echo "$name: the sound after the $1 seek to $2 is not the straight playback's:"
            diff "$W/want" "$W/got" | head -12
            fail=1
        elif [ $name = podkop ] && ! { grep -q ': sound [0-9]* music kuran.wav$' "$W/got" && grep -q ': music KURAN.WAV file kuran.wav playing 1 loop 1 ' "$W/got"; }; then
            echo "$name: no music voice at pass $2:"
            cat "$W/got"
            fail=1
        else
            echo "$name: $1 seek to $2: $(grep -c ': voice ' "$W/got") voices, music $(sed -n 's/.*: music \([^ ]*\) .*/\1/p' "$W/got"), the straight playback's"
        fi
    done
done
[ $n -gt 0 ] || { echo "no game packed here, skipped"; exit 77; }
[ $fail = 0 ] && echo "tasseekmusic: ok"
exit $fail
