#!/bin/sh
# one os window and one renderer from the launcher into the game: --launcher-key picks a game by itself, the
# trace lines (video.cpp traceWindow) give the window's id and the renderer at each step. sdl's dummy driver,
# windowed and fullscreen. usage: onewindow_test.sh <bloomoo> <games built> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/onewindow_test.sh BLOOMOO [GAMES_BUILT [PACKED_DATA]]
the launcher picks game 1 and game 2 by itself (--launcher-key) with sdl's dummy video driver; the
window id, the renderer, the size, the place and fullscreen stay the same from the launcher's window
being opened to the game's end, and only one window and one renderer are made. exits 77 (skipped)
below 2 games or without packed data with the launcher. ctest runs it as onewindow.

  -h, --help  this text

example:
  sh tests/shell/onewindow_test.sh build/mac/bloomoo 3 build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
if [ "${2:-2}" -lt 2 ] || [ ! -f "${3:-}/launcher/index.txt" ]; then
    echo "no launcher here (one game or nothing packed), skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy BLOOMOO_TRACE=1
export BLOOMOO_SETTINGS="$T/settings.ini"
for full in 0 1; do
    echo "fullscreen=$full" > "$BLOOMOO_SETTINGS"
    for key in 1 2; do
        mkdir -p "$T/save$full$key"
        "$BIN" --data "$3" --save "$T/save$full$key" --launcher-key $key --frames 30 2>"$T/err" >/dev/null || { echo "game $key failed"; tail -5 "$T/err"; exit 1; }
        grep '^video: ' "$T/err" | grep -v '^video: event\|^video: renderer' > "$T/lines"
        for step in opened "launcher done:" "game start:" closed; do
            grep -q "^video: $step window" "$T/lines" || { echo "game $key fullscreen $full: no '$step' line"; cat "$T/lines"; exit 1; }
        done
        # the same window and renderer on every line; from the launcher's end on the same size, place and
        # fullscreen too (the opened line is before the window goes fullscreen); one of each made
        n=$(sed -e 's/^video: [a-z :]*window \([0-9]*\) renderer \([0-9a-fx]*\) .*/\1 \2/' "$T/lines" | sort -u | wc -l)
        [ "$n" -eq 1 ] || { echo "game $key fullscreen $full: another window or renderer"; cat "$T/lines"; exit 1; }
        n=$(grep -v '^video: opened' "$T/lines" | sed -e 's/^video: [a-z :]*window/window/' | sort -u | wc -l)
        [ "$n" -eq 1 ] || { echo "game $key fullscreen $full: the window changed"; cat "$T/lines"; exit 1; }
        grep -q '(windows 1 renderers 1)$' "$T/lines" || { echo "game $key fullscreen $full: more than one window or renderer"; cat "$T/lines"; exit 1; }
        if [ $full = 1 ]; then grep -q ' fullscreen (' "$T/lines" || { echo "game $key: fullscreen lost"; cat "$T/lines"; exit 1; }; fi
        # nothing happens to the window from the pick on (going fullscreen at the start has its events before it)
        sed -n '/^video: launcher done:/,$p' "$T/err" | grep '^video: event' > "$T/events"
        [ -s "$T/events" ] && { echo "game $key fullscreen $full: window events after the pick"; cat "$T/events"; exit 1; }
    done
done
echo "onewindow ok"
