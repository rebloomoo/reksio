#!/bin/sh
# the game options box's "exit to launcher" (gamebox.h) on the desktop, the whole way in one process of sdl's dummy
# drivers: the launcher up, a game picked by its keys (BLOOMOO_LAUNCHER_KEYS, as a player's pick), escape opens the
# box, down and up go round to its last row, enter presses it; the game ends as a quit does and the launcher starts
# again (strictstop.h startLauncherAgain) and shows its first frame, then closes by itself (BLOOMOO_LAUNCHER_FRAMES).
# usage: tolauncher_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tolauncher_test.sh BLOOMOO [PACKED_DATA]
the launcher, a game picked by the arrows and enter, escape's box, "exit to launcher" by down, up and enter, and the
launcher again in the same process with its first frame. sdl's dummy drivers, the saves and settings in a folder of
the test's own. exits 77 (skipped) without the launcher's files or with fewer than two packed games. ctest runs it as
tolauncher.

  -h, --help  this text

example:
  sh tests/shell/tolauncher_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
if [ ! -f "$D/launcher/index.txt" ]; then
    echo "no launcher packed here, skipped"
    exit 77
fi
n=0
for g in rikn rikwa riwc ric riu risp; do [ -d "$D/$g" ] && n=$((n + 1)); done
if [ "$n" -lt 2 ]; then
    echo "fewer than two games packed: no launcher, skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home"
# a run that would write the user's application data stops instead (saveroot_test.sh)
export BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
# the first art lit, then down and right: rikn in a build of every game (any game does)
BLOOMOO_LAUNCHER_KEYS="down down right return" BLOOMOO_LAUNCHER_FRAMES=40 \
    "$BIN" --data "$D" --box-keys 200 "escape wait wait down wait up wait return" 2>"$T/log" >/dev/null
rc=$?
python3 -I - "$T/log" "$rc" <<'EOF2'
import sys
lines = [l.rstrip('\n') for l in open(sys.argv[1], encoding='latin-1')]
def at(text, start=0):
    for i in range(start, len(lines)):
        if text in lines[i]:
            return i
    return -1
first = at('launcher: first frame')
pressed = at('game box: exit to launcher', first + 1)
again = at('exit to launcher: the launcher starts again', pressed + 1)
second = at('launcher: first frame', again + 1)
closed = at('launcher: closed after', second + 1)
ok = first >= 0 and pressed > first and again > pressed and second > again and closed > second
print('launcher %d, exit pressed %d, started again %d, second launcher %d, closed %d, rc %s' % (first, pressed, again, second, closed, sys.argv[2]))
if not ok:
    print('\n'.join(lines[-30:]))
    sys.exit(1)
assert at('the launcher could not start again') < 0
EOF2
