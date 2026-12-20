#!/bin/sh
# the time played survives a kill: rikn runs with sdl's dummy drivers until its first checkpoint (10 s of play,
# its "play: rikn +10 s" line with BLOOMOO_PLAYCLOCK), then kill -9 (nothing caught, no flush at the end); the
# settings file must hold that checkpoint and the start as last played. waited on, not slept: a loaded machine
# (rosetta, a full ctest) counts less play in the same wall time (a frame over kPlayGapMs is not play).
# usage: playtime_kill_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/playtime_kill_test.sh BLOOMOO PACKED_DATA
runs rikn (sdl's dummy video and audio, background pause off) until its log says the first checkpoint was
written (the checkpoint every 10 s of play, playtime.h; at most 90 s), kills it with kill -9 and checks that
the settings file holds played.rikn of 10 s or more and lastPlayed.rikn from the start; then a sigterm after
7 s, before any checkpoint, which must write what was counted (its own "play:" line, the same seconds in the
file). exits 77 (skipped) without packed rikn data. ctest runs it as playtime_kill.

  -h, --help  this text

example:
  sh tests/shell/playtime_kill_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
DATA=${2:-}
if [ ! -f "$DATA/rikn/index.txt" ]; then
    echo "no packed rikn data here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini"
# each write of the clock said on stderr (playtime.cpp PlayClock::flush): the checkpoint waited on below
export BLOOMOO_PLAYCLOCK=1
printf 'pauseUnfocused=0\n' > "$BLOOMOO_SETTINGS"
start=$(date +%s)
"$BIN" --data "$DATA" --game rikn --save "$T/save" > "$T/log" 2>&1 &
pid=$!
waited=0
while ! grep -q '^play: rikn +' "$T/log" 2>/dev/null; do
    if ! kill -0 "$pid" 2>/dev/null; then
        echo "the game ended by itself:"
        tail -5 "$T/log"
        exit 1
    fi
    if [ "$waited" -ge 450 ]; then
        echo "no checkpoint in 90 s:"
        tail -5 "$T/log"
        kill -9 "$pid"
        exit 1
    fi
    sleep 0.2
    waited=$((waited + 1))
done
kill -9 "$pid"
wait "$pid" 2>/dev/null
echo "checkpoint after $(($(date +%s) - start)) s: $(grep '^play: rikn +' "$T/log" | head -1)"
played=$(sed -n 's/^played\.rikn=//p' "$BLOOMOO_SETTINGS")
last=$(sed -n 's/^lastPlayed\.rikn=//p' "$BLOOMOO_SETTINGS")
echo "after kill -9: played.rikn=${played:-none} lastPlayed.rikn=${last:-none}"
[ -n "$played" ] && [ "$played" -ge 10 ] || { echo "the checkpoint is not there"; cat "$BLOOMOO_SETTINGS"; exit 1; }
[ -n "$last" ] && [ "$last" -ge "$start" ] || { echo "last played not written at the start"; exit 1; }
# sigterm: sdl makes it a quit, the clock is written to the second on the way out (under a checkpoint here: 7 s
# of wall time count 7 s of play at most). the file holds what its own line on the way out says
printf 'pauseUnfocused=0\n' > "$BLOOMOO_SETTINGS"
"$BIN" --data "$DATA" --game rikn --save "$T/save" > "$T/log" 2>&1 &
pid=$!
sleep 7
kill -TERM "$pid"
wait "$pid" 2>/dev/null
played=$(sed -n 's/^played\.rikn=//p' "$BLOOMOO_SETTINGS")
said=$(sed -n 's/^play: rikn +\([0-9]*\) s$/\1/p' "$T/log")
echo "after sigterm at 7 s: played.rikn=${played:-none}, written on the way out: ${said:-nothing}"
[ -n "$played" ] && [ "$played" -ge 1 ] && [ "$played" -lt 10 ] && [ "$said" = "$played" ] || { echo "not written on sigterm"; cat "$BLOOMOO_SETTINGS"; tail -5 "$T/log"; exit 1; }
echo "playtime kill ok"
