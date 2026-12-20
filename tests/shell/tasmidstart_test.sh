#!/bin/sh
# a tas recording started in the middle of a game (the game box's "start tas recording": the state at that pass, the
# save folder with it) in each of the six games: the game goes on recording (no hold), the movie it writes plays back
# in sync. usage: tasmidstart_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasmidstart_test.sh BLOOMOO [PACKED_DATA]
each packed game, a hidden window: escape at frame 600, the box's "start tas recording" row; the recording goes on to
frame 1200 and is written; played back headless it is in sync. games not packed are left out; none: exits 77
(skipped). sdl's dummy audio, the saves in a folder of the test's own. ctest runs it as tasmidstart.

  -h, --help  this text

example:
  sh tests/shell/tasmidstart_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy BLOOMOO_HIDDENWINDOW=1 TMPDIR="$T"
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
fail=0
n=0
for g in rikn rikwa riwc ric riu risp; do
    [ -d "$D/$g" ] || continue
    n=$((n + 1))
    mkdir -p "$T/$g"
    "$BIN" --data "$D" --game $g --save "$T/$g/save" --frames 1200 --box-keys 600 "escape wait wait down down down return" \
        2>"$T/$g/rec" >/dev/null || { echo "$g: the run failed"; tail -20 "$T/$g/rec"; fail=1; continue; }
    grep -q "^game box: tas here" "$T/$g/rec" || { echo "$g: the box's row was not start tas recording"; grep "box:" "$T/$g/rec" | tail -3; fail=1; continue; }
    m=$(sed -n 's/^tas: wrote \(.*\) (\([0-9]*\) passes.*/\1 \2/p' "$T/$g/rec" | tail -1)
    f=${m% *}; p=${m##* }
    [ -n "$f" ] && [ "${p:-0}" -gt 500 ] || { echo "$g: the recording held or wrote nothing ($m)"; grep "^tas:" "$T/$g/rec"; fail=1; continue; }
    "$BIN" --data "$D" --tas-play "$f" --headless 2>"$T/$g/play" >/dev/null
    # (the first pass's picture after the state's start may differ between the recording's window, whose frames may
    # still decode, and the headless playback: the picture's hash of pass 0 alone, the game in sync)
    grep -Eq "^tas: in sync, $p passes checked(, the picture differs from pass 0)?$" "$T/$g/play" ||
        { echo "$g: the movie does not play back in sync"; grep "^tas:" "$T/$g/play"; fail=1; }
    if grep -q "^tas: screen differs at pass [1-9]" "$T/$g/play"; then echo "$g: the picture differs past the start"; fail=1; fi
done
[ $n = 0 ] && { echo "no game packed here, skipped"; exit 77; }
[ $fail = 0 ] && echo "tasmidstart: ok ($n games)"
exit $fail
