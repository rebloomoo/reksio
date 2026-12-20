#!/bin/sh
# the launcher with sdl's dummy video driver: two games in a data folder bring it up, the picture
# comes out; one game goes without. usage: launcher_shot_test.sh <bloomoo> <games built> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF'
usage: tests/shell/launcher_shot_test.sh BLOOMOO [GAMES_BUILT [PACKED_DATA]]
the launcher with sdl's dummy video driver: packed data with several games give its picture, one
game goes without. exits 77 (skipped) when GAMES_BUILT is below 2. ctest runs it as launcher_shot.

  -h, --help  this text

example:
  sh tests/shell/launcher_shot_test.sh build/mac/bloomoo 2
EOF
    exit 0 ;;
esac
BIN=$1
if [ "${2:-2}" -lt 2 ]; then
    echo "one game in this build: no launcher, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
mkdir -p "$T/data/rikwa" "$T/data/rikn"
: > "$T/data/rikn/index.txt"
: > "$T/data/rikwa/index.txt"
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
# the real picture when there are packed data
if [ -f "$3/launcher/index.txt" ]; then
    "$BIN" --data "$3" --launcher-shot "$T/two.png" || { echo "launcher failed"; exit 1; }
    [ -s "$T/two.png" ] || { echo "no picture"; exit 1; }
    "$BIN" --data "$3" --launcher-shot "$T/hover.png" --launcher-hover 4 || { echo "launcher failed"; exit 1; }
    cmp -s "$T/two.png" "$T/hover.png" && { echo "hovering changes nothing"; exit 1; }
    # the settings over it, from a file of their own: each one changed shows another value in its row
    export BLOOMOO_SETTINGS="$T/settings.ini"
    : > "$BLOOMOO_SETTINGS"
    "$BIN" --data "$3" --launcher-shot "$T/set.png" --launcher-settings || { echo "launcher settings failed"; exit 1; }
    cmp -s "$T/two.png" "$T/set.png" && { echo "the settings do not show"; exit 1; }
    for kv in aliasing=3 scaling=2 pauseUnfocused=0 fullscreen=1; do
        echo "$kv" | tr , '\n' > "$BLOOMOO_SETTINGS"
        "$BIN" --data "$3" --launcher-shot "$T/set-$kv.png" --launcher-settings || { echo "launcher settings failed"; exit 1; }
        cmp -s "$T/set.png" "$T/set-$kv.png" && { echo "$kv: the row shows no change"; exit 1; }
    done
    # a game's menu over it, the settings' pane with that game's rows; the time played in its first row
    : > "$BLOOMOO_SETTINGS"
    "$BIN" --data "$3" --launcher-shot "$T/menu.png" --launcher-menu 4 || { echo "launcher menu failed"; exit 1; }
    cmp -s "$T/two.png" "$T/menu.png" && { echo "the menu does not show"; exit 1; }
    cmp -s "$T/set.png" "$T/menu.png" && { echo "the menu is the settings"; exit 1; }
    echo played.rikn=7260 > "$BLOOMOO_SETTINGS"
    "$BIN" --data "$3" --launcher-shot "$T/menu-played.png" --launcher-menu 4 || { echo "launcher menu failed"; exit 1; }
    cmp -s "$T/menu.png" "$T/menu-played.png" && { echo "the time played does not show"; exit 1; }
    unset BLOOMOO_SETTINGS
    # a disc image as if dropped (discid.h), where the images are next to the repository: ric 1.0's opens the engine
    # picker, ric's own engine the best; zwierzeta's (no ann file) says not supported; each its own picture
    DISCS=$(cd "$(dirname "$0")/../.." && pwd)/..
    R10="$DISCS/Reksio i Czarodzieje (wersja 1.0).iso" PRZ="$DISCS/Reksio i Zwierzeta.iso"
    if [ -f "$R10" ] && [ -f "$PRZ" ]; then
        "$BIN" --data "$3" --launcher-shot "$T/disc-pick.png" --launcher-disc "$R10" 2>"$T/err" || { echo "the disc pane failed"; exit 1; }
        grep -q "engine PIKLIB8 2004-05-11.*best port ric" "$T/err" || { echo "ric 1.0's engine or best port not named"; cat "$T/err"; exit 1; }
        "$BIN" --data "$3" --launcher-shot "$T/disc-no.png" --launcher-disc "$PRZ" || { echo "the disc pane failed"; exit 1; }
        cmp -s "$T/two.png" "$T/disc-pick.png" && { echo "the disc pane does not show"; exit 1; }
        cmp -s "$T/disc-pick.png" "$T/disc-no.png" && { echo "a game not supported shows the ports"; exit 1; }
    fi
fi
rm "$T/data/rikn/index.txt"
"$BIN" --data "$T/data" --launcher-shot "$T/one.png" || { echo "one game failed"; exit 1; }
[ ! -e "$T/one.png" ] || { echo "a launcher for one game"; exit 1; }
"$BIN" --data "$T/data" --game nosuch 2>"$T/err" && { echo "--game nosuch went on"; exit 1; }
grep -q "no game called nosuch" "$T/err" || { echo "--game nosuch does not say so"; cat "$T/err"; exit 1; }
echo "launcher_shot ok"
