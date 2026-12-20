#!/bin/bash
# scenediff.sh GAMECOPY OUTDIR SCENE SECONDS [EVENTS]
# START jumps to SCENE in the game copy (startat.py), then the original runs under wine with
# sound and the replayed EVENTS, the rewrite (build/mac/bloomoo, muted, headless) runs the same
# copy and events for SECONDS*60 frames, and diff.py compares them (frame change signals left
# out: a real time run against a 60 Hz one). wine is killed by run_wine.sh after SECONDS.
# by default both run on the same clock and seeds: the original on a virtual clock of 60 passes a
# second with srand(0) (patch_dll.py --virtual-clock --fixed-random), the rewrite with
# BLOOMOO_FIXEDRANDOM=1; the events count from the first pass in both. WINETRACE_REALTIME=1 runs
# the original in real time with its own seeds as before (events from the scene's start).
# WINETRACE_RAND=1 traces every rand() on both sides ("rnd" lines). each is a debug string in
# wine, slow enough in a scene that draws thousands a pass (a SPEAKING node that finds no talk
# event draws 10000) to put the sounds, which go on in real time, many passes off: off by default
case "${1:-}" in
-h|--help)
    cat <<'EOF'
usage: tools/winetrace/scenediff.sh GAMECOPY OUTDIR SCENE SECONDS [EVENTS]
START jumps to SCENE in the game copy, the original runs it under wine, the rewrite
(build/mac/bloomoo, muted, headless) runs the same copy and events, and diff.py compares them.
writes OUTDIR/SCENE.dll, .ours and .diff, and prints the diff's summary lines.

EVENTS is an --events string, or clicks:START,EVERY,COUNT,SEED for tools/winetrace/clicks.py.

  -h, --help  this text

environment (besides run_wine.sh's WINETRACE_DLLS and WINETRACE_DEBUG):
  WINETRACE_REALTIME   the original in real time with its own seeds (no virtual clock)
  WINETRACE_RAND       trace every rand() on both sides (slow in wine)
  WINETRACE_PRELUDE    script run in START before the jump (startat.py CODE)
  WINETRACE_EVENTS_SLOW  with events, wine's time as a factor of SECONDS (default 1), for a busy machine
  WINETRACE_SLOWDOWN   wine's time as a factor of SECONDS (default 3)
  WINETRACE_OWNSOUNDS  the rewrite keeps its own sound lengths
  WINETRACE_SKIP       regex of lines diff.py leaves out
  WINETRACE_AFTERWINE  shell command run between the two sides (pixeldiff.py moves the original's dumps)

example:
  tools/winetrace/scenediff.sh ../copy/game /tmp/diff DZUNGLA 20 clicks:300,120,15,1
EOF
    exit 0 ;;
esac
set -e
game=$1; out=$2; scene=$3; secs=$4; events=${5:-}
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
mkdir -p "$out"
# "clicks:START,EVERY,COUNT,SEED" expands through clicks.py
case "$events" in
clicks:*) IFS=, read -r c1 c2 c3 c4 <<< "${events#clicks:}"; events=$(python3 -I "$here/clicks.py" $c1 $c2 $c3 $c4) ;;
esac
# WINETRACE_PRELUDE: script run in START before the jump (startat.py CODE)
python3 -I "$here/startat.py" "$game" "$scene" "${WINETRACE_PRELUDE:-}"
# the original writes its saves into the game folder (common\save: GLOBAL_INFO.DTA, SLOTn.DTA),
# and the rewrite reads what its own --save folder lacks from there: both start from the folder
# as it was, and the next scene too
saves="$out/.saves-$scene"
rm -rf "$saves"; cp -R "$game/common/save" "$saves"
restore() { rm -rf "$game/common/save"; cp -R "$saves" "$game/common/save"; }
if [ -n "$WINETRACE_REALTIME" ]; then
  # the replay clock starts at the first poll after the target scene began (the 2nd
  # initialize): the original loads in real time, the rewrite in no game time
  WINETRACE_SOUND=1 WINETRACE_BASESCENE=2 WINETRACE_EVENTS="$events" bash "$here/run_wine.sh" "$game" "$((secs * ${WINETRACE_EVENTS_SLOW:-1}))" "$out/$scene.dll" -window
  fixed=
else
  # a load takes no time on the virtual clock: frame F of the events is pass F in both. wine
  # gets three times the time (WINETRACE_SLOWDOWN) for its loads and the input gate, which in
  # a busy scene holds it to 25-40 passes a second (at most 60);
  # diff.py --ticks compares only the passes both ran
  WINETRACE_VCLOCK=1 WINETRACE_FIXEDRANDOM=1 WINETRACE_SOUND=1 WINETRACE_BASESCENE=0 WINETRACE_EVENTS="$events" \
    bash "$here/run_wine.sh" "$game" $((secs * ${WINETRACE_SLOWDOWN:-3} + 20)) "$out/$scene.dll" -window
  fixed=1
fi
[ -n "$WINETRACE_AFTERWINE" ] && eval "$WINETRACE_AFTERWINE"
restore
rm -rf "$out/save-$scene"
# an empty variable still counts as set for getenv: only the ones wanted are passed
envs=(SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy BLOOMOO_DLLTRACE=1)
# the original's GetTickCount moves every ms under wine, and on the virtual clock it is the pass's ms
# (patch_dll.py's vtick: 1000 + ceil(pass * 1000 / 60)). the rewrite's CXTimer and riwc's animation clock read
# the 15.625 ms steps of a real NT GetTickCount (timers.cpp, anim.cpp) unless BLOOMOO_TICKSTEP_MS is set: 1 here,
# as for every wine compare. without it a 50 ms TIMER fires a pass late on four of every five ticks
# (timer50). a step the caller set is kept
envs+=(BLOOMOO_TICKSTEP_MS="${BLOOMOO_TICKSTEP_MS:-1}")
# a script's cursor warp tells no move, as the original's polls (Input::setCursorPos's guard, an intended exception,
# is the rewrite's own)
envs+=(BLOOMOO_NOWARPMOVE=1)
[ -n "$fixed" ] && envs+=(BLOOMOO_FIXEDRANDOM=1)
# a SOUND ends on the pass the original's trace shows its ONFINISHED (DirectSound plays in
# real time there); WINETRACE_OWNSOUNDS=1 keeps the rewrite's own lengths
[ -n "$fixed" ] && [ -z "$WINETRACE_OWNSOUNDS" ] && envs+=(BLOOMOO_SOUNDENDS="$out/$scene.dll")
[ -n "$WINETRACE_RAND" ] && envs+=(BLOOMOO_TRACERAND=1)
[ -n "$WINETRACE_APOS" ] && envs+=(BLOOMOO_TRACEAPOS=1)
[ -n "$WINETRACE_PHYS" ] && envs+=(BLOOMOO_TRACEPHYS=1)
env "${envs[@]}" "${BLOOMOO_BIN:-$root/build/mac/bloomoo}" --data "$game" \
  --save "$out/save-$scene" --headless --frames $((secs * 60)) ${events:+--events "$events"} 2> "$out/$scene.ours"
if [ -n "$fixed" ]; then
  # the same passes on the same clock: frame changes compare too, up to the rewrite's last pass
  python3 -I "$here/diff.py" "$out/$scene.dll" "$out/$scene.ours" --ticks $((secs * 60)) ${WINETRACE_SKIP:+--skip "$WINETRACE_SKIP"} --max 30 --context 4 > "$out/$scene.diff"
else
  python3 -I "$here/diff.py" "$out/$scene.dll" "$out/$scene.ours" --skip ONFRAMECHANGED --max 30 --context 4 > "$out/$scene.diff"
fi
restore; rm -rf "$saves"
grep '^==' "$out/$scene.diff"
