#!/bin/sh
# a zip of a game's folder as a custom disc (isofs.h, dropzip.h isGameData): --data game.zip runs the game it holds,
# with one folder around the game and without; dropped on the launcher it opens the disc's pane; dropped over a running
# game it is refused with the pane's words. the zips are made from a copy of RiKwA-Patched (a clone where the file
# system has them), never the folder itself. usage: gamezip_test.sh <bloomoo> <packed data> <games folder>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/gamezip_test.sh BLOOMOO PACKED_DATA GAMES_FOLDER
RiKwA-Patched of GAMES_FOLDER copied and zipped twice (tools/gamezip.py: under RiKwA/ and at the top, small files
deflated, big ones stored). each zip run with --data and no --game: identified as rikwa and run on rikwa's engine,
its saves in the test's own folder. one dropped on the launcher (--launcher-drop): the disc's pane, not a save's.
one dropped over a running rikwa of the packed data (--drop-at): "game data" refused. sdl's dummy drivers.
exits 77 (skipped) without RiKwA-Patched or rikwa's packed data. ctest runs it as gamezip.

  -h, --help  this text

example:
  sh tests/shell/gamezip_test.sh build/mac/bloomoo build/mac/data ..
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
G=${3:-}/RiKwA-Patched
HERE=$(cd "$(dirname "$0")/../.." && pwd)
if [ ! -d "$G/dane" ] || [ ! -f "$D/launcher/index.txt" ] || [ ! -d "$D/rikwa" ]; then
    echo "no RiKwA-Patched or rikwa packed here, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'chmod -R u+w "$T" 2>/dev/null; rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_NOPREF=1 BLOOMOO_SAVE_ROOT="$T/root"
# a copy of the game's data: a clone (apfs) or a plain copy
cp -cR "$G" "$T/RiKwA" 2>/dev/null || cp -R "$G" "$T/RiKwA" || { echo "the copy failed"; exit 1; }
python3 -I "$HERE/tools/gamezip.py" "$T/RiKwA" "$T/top.zip" --top RiKwA >/dev/null || { echo "the zip failed"; exit 1; }
python3 -I "$HERE/tools/gamezip.py" "$T/RiKwA" "$T/flat.zip" >/dev/null || { echo "the zip failed"; exit 1; }
chmod -R u+w "$T/RiKwA"; rm -rf "$T/RiKwA"
has() { grep -q "$2" "$T/log-$1" || { echo "$1: no line $2"; grep -v '^video: ' "$T/log-$1" | tail -20; exit 1; }; }
hasnt() { if grep -q "$2" "$T/log-$1"; then echo "$1: a line $2"; grep -v '^video: ' "$T/log-$1" | tail -20; exit 1; fi; }
for z in top flat; do
    mkdir -p "$T/save-$z"
    BLOOMOO_TRACE=1 "$BIN" --data "$T/$z.zip" --save "$T/save-$z" --frames 300 2>"$T/log-$z" >/dev/null || { echo "the run of $z.zip failed"; tail -20 "$T/log-$z"; exit 1; }
    has $z "^disc .*$z.zip: game rikwa (1.00), engine BLOOMOODLL 2007-03-12 (the port's), [0-9]* ann files, best port rikwa$"
    [ $z = top ] && has $z "^vfs: .*top.zip: the game's folder is rikwa/$"
    # the game's scenes from the zip, as from the folder (BLOOMOO_TRACE)
    has $z '^scene START$'
    has $z '^scene CUTSCENKI$'
    has $z '^music dziki_zachod.wav$'
done
# dropped on the launcher: the disc's pane (gamepicker.cpp discChosen), not a save's; enter runs the best engine on it
mkdir -p "$T/save-launcher"
BLOOMOO_TRACE=1 "$BIN" --data "$D" --save "$T/save-launcher" --frames 120 --launcher-drop "$T/top.zip" yes 2>"$T/log-launcher" >/dev/null || { echo "the launcher run failed"; tail -20 "$T/log-launcher"; exit 1; }
has launcher "^disc .*top.zip: game rikwa (1.00), engine BLOOMOODLL 2007-03-12 (the port's), [0-9]* ann files (0 in cabinets), best port rikwa$"
has launcher "^vfs: .*top.zip: the game's folder is rikwa/$"
has launcher '^scene START$'
hasnt launcher '^drop: '
# over a running game: refused, the game goes on
mkdir -p "$T/save"
"$BIN" --data "$D" --save "$T/save" --game rikwa --frames 120 --drop-at 60 "$T/flat.zip" yes 2>"$T/log-ingame" >/dev/null || { echo "the in-game run failed"; tail -20 "$T/log-ingame"; exit 1; }
has ingame "^drop: game data: a game's data opens in the launcher: leave the game, then drop the zip there.$"
hasnt ingame '^restart: '
echo "gamezip ok"
