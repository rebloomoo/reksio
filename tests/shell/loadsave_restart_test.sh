#!/bin/sh
# the mac app's game options box (gamebox.h): "load save" replaces the running game's saves, the game ends and starts
# again by itself in the same window with the loaded saves (as the page's box starts it again in the same page).
# --load-save-at gives the zip without the open dialog. usage: loadsave_restart_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/loadsave_restart_test.sh BLOOMOO [PACKED_DATA]
rikn with saves of its own; at frame 60 the game options box loads a zip of other saves (the second press given, as
there are saves to replace); the game ends and starts again: the window opened once and found open by the second
run, one window and renderer (sdl's dummy driver, BLOOMOO_TRACE), the save folder holds the zip's files and not the
old ones. exits 77 (skipped) without rikn's packed data or the launcher's files. ctest runs it as loadsave_restart.

  -h, --help  this text

example:
  sh tests/shell/loadsave_restart_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
if [ ! -f "$D/launcher/index.txt" ] || [ ! -d "$D/rikn" ]; then
    echo "no rikn or launcher packed here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy BLOOMOO_TRACE=1
export BLOOMOO_SETTINGS="$T/settings.ini"
mkdir -p "$T/save/common/save"
printf 'old' > "$T/save/common/save/old.dta"
# a zip of rikn's saves as "download save" makes them: the files and the game's mark
python3 -I - "$T/rikn-save-20261113-1200.zip" <<'EOF2'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1], 'w') as z:
    z.writestr('common/save/slot9.dta', 'escmenu loaded')
    z.writestr('.bloomoo-game', 'rikn')
EOF2
"$BIN" --data "$D" --save "$T/save" --game rikn --frames 200 --load-save-at 60 "$T/rikn-save-20261113-1200.zip" 2>"$T/err" >/dev/null || { echo "the run failed"; tail -20 "$T/err"; exit 1; }
grep -q '^load save: 1 files, the game starts again$' "$T/err" || { echo "no restart line"; grep -v '^video: event' "$T/err" | tail -20; exit 1; }
# the window opened once by the first run (--game: no launcher); the second run finds it open (its "game start")
n=$(grep -c '^video: game start: window' "$T/err")
[ "$n" -eq 1 ] || { echo "game start $n times, not once"; grep '^video: ' "$T/err" | grep -v '^video: event'; exit 1; }
[ "$(grep -c '^video: opened' "$T/err")" -eq 1 ] || { echo "the window opened again"; grep '^video: ' "$T/err"; exit 1; }
grep '^video: ' "$T/err" | grep -v '^video: event\|^video: renderer' > "$T/lines"
n=$(sed -e 's/^video: [a-z :]*window \([0-9]*\) renderer \([0-9a-fx]*\) .*/\1 \2/' "$T/lines" | sort -u | wc -l)
[ "$n" -eq 1 ] || { echo "another window or renderer"; cat "$T/lines"; exit 1; }
grep -q '(windows 1 renderers 1)$' "$T/lines" || { echo "more than one window or renderer made"; cat "$T/lines"; exit 1; }
[ "$(grep -c '^video: closed' "$T/lines")" -eq 1 ] || { echo "the window closed before the end"; cat "$T/lines"; exit 1; }
[ -f "$T/save/common/save/old.dta" ] && { echo "the old save is still there"; exit 1; }
[ "$(cat "$T/save/common/save/slot9.dta" 2>/dev/null)" = "escmenu loaded" ] || { echo "the loaded save is not there"; find "$T/save" -type f; exit 1; }
echo "loadsave_restart ok"
