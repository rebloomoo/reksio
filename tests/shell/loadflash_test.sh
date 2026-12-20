#!/bin/sh
# no black frame between a save state's loading picture and the started game's first.
# usage: loadflash_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/loadflash_test.sh BLOOMOO [PACKED_DATA]
rikwa: a state saved from the game options box, then loaded from it at several frames of the run, the started game
without a picture of its own for its first 0 to 3 frames (BLOOMOO_LEAVEFIRST: as when its first frames run no pass).
every picture that goes to the window is traced (BLOOMOO_PRESENTTRACE): from the loading picture on none is cleared or
black, the started game's own come after it. the game started again in the window had set its filter and scaling,
which asked for the picture to be drawn anew, and a frame with no picture of its own cleared the window for it.
sdl's dummy drivers, the saves in a folder of the test's own. exits 77 (skipped) without rikwa's packed data or the
launcher's files. ctest runs it as loadflash.

  -h, --help  this text

example:
  sh tests/shell/loadflash_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
if [ ! -f "$D/launcher/index.txt" ] || [ ! -d "$D/rikwa" ]; then
    echo "no rikwa or launcher packed here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini"
# a run that would write the user's application data stops instead (saveroot_test.sh)
export BLOOMOO_NOPREF=1
export BLOOMOO_DIALOG_SAVE=- BLOOMOO_DIALOG_OPEN=-
S="$T/save"
mkdir -p "$S"
"$BIN" --data "$D" --save "$S" --game rikwa --frames 160 --box-keys 100 "escape down down down down down return" 2>"$T/log-save" >/dev/null ||
    { echo "the save failed"; tail -20 "$T/log-save"; exit 1; }
grep -q '^state box: state saved (' "$T/log-save" || { echo "no state saved"; tail -20 "$T/log-save"; exit 1; }
fails=0
for at in 40 61 62 63 90; do
    for leave in 0 1 2 3; do
        log="$T/log-$at-$leave"
        BLOOMOO_PRESENTTRACE=1 BLOOMOO_LEAVEFIRST=$leave "$BIN" --data "$D" --save "$S" --game rikwa --frames 300 \
            --box-keys $at "escape down down down down down down return" 2>"$log" >/dev/null || { echo "the load at $at failed"; tail -20 "$log"; exit 1; }
        grep -q '^restart: rikwa starts again$' "$log" || { echo "load at $at: the game did not start again"; tail -20 "$log"; exit 1; }
        # from the loading picture on: what went to the window
        sed -n '/^state: loading shown at frame /,$p' "$log" | grep '^video: presented ' > "$T/shown"
        line=$(awk '
            { split($0, a, " "); what = a[3]; luma = a[5] + 0 }
            what == "cleared" || luma < 20 { bad++ }
            what == "held" { held++ }
            END { printf "%d presented, %d held, %d cleared or black", NR, held, bad + 0; exit bad > 0 }' "$T/shown") || {
            echo "load at frame $at, the started game $leave frames without a picture: $line"
            fails=$((fails + 1))
            continue
        }
        [ "$(wc -l < "$T/shown")" -ge 20 ] || { echo "load at $at, $leave: too few pictures after it"; cat "$T/shown"; exit 1; }
        echo "load at frame $at, the started game $leave frames without a picture: $line"
    done
done
[ "$fails" = 0 ] || { echo "$fails loads with a black frame"; exit 1; }
echo "no black frame over the loads"
