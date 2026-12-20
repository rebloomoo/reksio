#!/bin/sh
# the right click and the debug overlay's animo menu (debugmenu.h) in rikn's MAPA: with the overlay off the right click
# is the game's everywhere (as in the original); with it on the menu opens, but over a map piece (ANNARROWA / B / C,
# whose MOUSE:ONCLICK^RIGHT turns the piece being dragged) the right click stays the game's and shift with it opens
# the menu. usage: rightmenu_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/rightmenu_test.sh BLOOMOO [PACKED_DATA]
rikn's MAPA right clicked by the box keys: the overlay off, the game's (MOUSE ONCLICK^RIGHT, no menu) on a piece and
on the background; the overlay on (f1), over ANNARROWA the game's, on the background the menu, over ANNARROWA with shift
the menu on it. sdl's dummy drivers, the saves in a folder of the test's own. exits 77 (skipped) without rikn packed.
ctest runs it as rightmenu.

  -h, --help  this text

example:
  sh tests/shell/rightmenu_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/rikn" ] || { echo "rikn not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
fail=0
run() {
    BLOOMOO_SIGNALS=1 "$BIN" --data "$D" --game rikn --scene MAPA --frames 200 --box-keys 120 "$2" 2>"$T/$1" >/dev/null ||
        { echo "the run $1 failed"; tail -20 "$T/$1"; exit 1; }
}
has() { grep -q "$2" "$T/$1" || { echo "$1: no line $2"; fail=1; }; }
hasnt() { ! grep -q "$2" "$T/$1" || { echo "$1: a line $2"; fail=1; }; }
# (ANNARROWA's middle where the scene starts: 635,128)
run offarrow "move:635,128 wait rpress:635,128 rlift:635,128 wait"
has offarrow '^sig MOUSE ONCLICK^RIGHT'
hasnt offarrow '^debug menu: at'
run offbackground "move:300,500 wait rpress:300,500 rlift:300,500 wait"
has offbackground '^sig MOUSE ONCLICK^RIGHT'
hasnt offbackground '^debug menu: at'
run arrow "f1 wait move:635,128 wait rpress:635,128 rlift:635,128 wait"
has arrow '^sig MOUSE ONCLICK^RIGHT'
hasnt arrow '^debug menu: at'
run background "f1 wait move:300,500 wait rpress:300,500 rlift:300,500 wait"
has background '^debug menu: at 300,500 on '
hasnt background '^sig MOUSE ONCLICK^RIGHT'
run shift "f1 wait move:635,128 wait shift:1 rpress:635,128 rlift:635,128 shift:0 wait"
has shift '^debug menu: at 635,128 on ANNARROWA: hide$'
hasnt shift '^sig MOUSE ONCLICK^RIGHT'
[ $fail = 0 ] && echo "rightmenu: ok"
exit $fail
