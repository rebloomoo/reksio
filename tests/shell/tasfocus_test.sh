#!/bin/sh
# a movie's focus lines: WM_ACTIVATEAPP before the pass. the game starts active (the exe's WinMain calls
# OnActivateApp(TRUE) after the CWindow constructor), so the first `focus off` already stops riwc's CWindow::Tick
# 0x100e9ae0 (it runs nothing while +0xac is 0) and `focus on` starts it again; a `focus on` while active is nothing.
# usage: tasfocus_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/tasfocus_test.sh BLOOMOO [PACKED_DATA]
a riwc movie of 300 passes recorded headless from power-on, then played three ways with the dll trace on
(BLOOMOO_DLLTRACE=1, one "dll tick" line per CWindow::Tick that runs): as recorded (300 ticks), with
`100 focus off` and `200 focus on` added (200 ticks: none from pass 100 to 199), and with a lone `100 focus on`
(300 ticks: the window is already active). the edited movies are played with --tas-no-verify. sdl's dummy audio and
video, the saves in a folder of the test's own. exits 77 (skipped) without riwc packed. ctest runs it as tasfocus.

  -h, --help  this text

example:
  sh tests/shell/tasfocus_test.sh build/mac/bloomoo build/mac/data
EOF2
    exit 0 ;;
esac
BIN=$1
D=${2:-}
[ -d "$D/riwc" ] || { echo "riwc not packed here, skipped"; exit 77; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy SDL_VIDEO_DRIVER=dummy TMPDIR="$T" BLOOMOO_STRICT=1
export BLOOMOO_SETTINGS="$T/settings.ini" BLOOMOO_SAVE_ROOT="$T/saves" HOME="$T/home" CFFIXED_USER_HOME="$T/home" BLOOMOO_NOPREF=1
mkdir -p "$T/saves" "$T/home"
"$BIN" --data "$D" --game riwc --headless --frames 300 --tas-record "$T/m.tas" 2>"$T/rec" >/dev/null ||
    { echo "the recording failed"; tail -20 "$T/rec"; exit 1; }
# the body's lines go before `end`, a pass's lines in the file's order
python3 -I - "$T/m.tas" <<'PY' || { echo "the movie could not be edited"; exit 1; }
import sys
p = sys.argv[1]
L = open(p).read().split('\n')
j = [k for k, l in enumerate(L) if l.startswith('end ')][0]
for name, extra in (('off', ['100 focus off', '200 focus on']), ('on', ['100 focus on'])):
    open(p[:-4] + '-' + name + '.tas', 'w').write('\n'.join(L[:j] + extra + L[j:]))
PY
ticks() {
    BLOOMOO_DLLTRACE=1 "$BIN" --data "$D" --game riwc --headless --tas-play "$1" --tas-no-verify 2>"$1.err" >/dev/null ||
        { echo "playing $1 failed" >&2; tail -5 "$1.err" >&2; echo x; return; }
    grep -c '^dll tick' "$1.err"
}
fail=0
for c in "m.tas 300" "m-off.tas 200" "m-on.tas 300"; do
    set -- $c
    n=$(ticks "$T/$1")
    [ "$n" = "$2" ] || { echo "$1: $n ticks, not $2"; fail=1; }
done
grep -q "^100 focus off" "$T/m-off.tas" || fail=1
[ $fail = 0 ] && echo "tasfocus: ok"
exit $fail
