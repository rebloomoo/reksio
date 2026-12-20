#!/bin/sh
# a check's run never writes the user's application data (tilemenu.h setDesktopSaveRoot): with --save DIR every save
# folder, the states and the settings file go beside DIR, with BLOOMOO_SAVE_ROOT under it. usage:
# saveroot_test.sh <bloomoo> <packed data>
case "${1:-}" in
-h|--help)
    cat <<'EOF2'
usage: tests/shell/saveroot_test.sh BLOOMOO [PACKED_DATA]
every run has BLOOMOO_NOPREF=1: a run that asks sdl for the pref path (<app data>/rebloomoo/...) stops there with
"pref path asked: NAME" and exit code 70, before anything is made, so a run that ends well wrote nothing there.
first the guard itself: rikwa with no --save asks for it. then with --save DIR: rikwa runs and saves a state
(--state-save); all data dropped over it (rikwa's saves into DIR, another game's into DIR's parent, the settings and
play records into DIR's parent's settings/); the launcher. then BLOOMOO_SAVE_ROOT with no --save: rikwa's folder
under it. HOME and CFFIXED_USER_HOME (what macos's pref path follows) are a folder of the test's own, and nothing
appears under its Library; a seeded tripwire pref folder in the temp home comes out byte for byte the same. exits 77 (skipped) without rikwa's packed data or the launcher's
files. ctest runs it as saveroot.

  -h, --help  this text

example:
  sh tests/shell/saveroot_test.sh build/mac/bloomoo build/mac/data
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
# (the user's real pref path is not looked at: the owner may be playing while the tests run, so its times prove
# nothing. a tripwire in its place: the temp home gets a seeded copy of the pref folder, which must come out byte
# for byte as it went in, with nothing added; with BLOOMOO_NOPREF any run that asked for it stops with exit 70)
# macos's pref path follows CFFIXED_USER_HOME (not HOME): the user's own folder stays out of reach whatever happens
export BLOOMOO_NOPREF=1 HOME="$T/home" CFFIXED_USER_HOME="$T/home"
# (both names: rebloomoo is the pref folder since 2026-11-19, bloomoo the one before it, which nothing reads or
# writes any more and which stays as the user left it)
TRIPS="$HOME/Library/Application Support"
[ "$(uname)" = Darwin ] || TRIPS="$HOME/.local/share"
for TRIP in "$TRIPS/rebloomoo" "$TRIPS/bloomoo"; do
    mkdir -p "$TRIP/save-rikwa/common/save" "$TRIP/settings"
    printf 'sentinel slot\n' > "$TRIP/save-rikwa/common/save/slot1.dta"
    printf 'sentinel=1\n' > "$TRIP/settings/settings.ini"
done
( cd "$TRIPS" && find rebloomoo bloomoo -type f -exec shasum {} + | sort ) > "$T/trip.before"
unset BLOOMOO_SETTINGS BLOOMOO_SAVE_ROOT
mkdir -p "$HOME"
W="$T/w"
S="$W/save"
mkdir -p "$S"
fail() { echo "$1"; [ -n "${2:-}" ] && grep -v '^video: ' "$T/log-$2" | tail -20; exit 1; }
run() {
    out=$1
    shift
    "$BIN" --data "$D" "$@" 2>"$T/log-$out" >/dev/null
    code=$?
    grep -q '^pref path asked' "$T/log-$out" && fail "$out: the pref path asked: $(grep '^pref path asked' "$T/log-$out")" "$out"
    [ "$code" = 0 ] || fail "the run $out failed ($code)" "$out"
}
python3 -I - "$T" <<'EOF2'
import sys, zipfile
d = sys.argv[1]
with zipfile.ZipFile(d + '/all.zip', 'w') as z:
    z.writestr('.bloomoo-game', 'all')
    z.writestr('bloomoo-data.json', '{"format":"bloomoo-data","version":1,"games":["rikn","rikwa"]}')
    z.writestr('settings.ini', 'aliasing=1\n')
    z.writestr('stats.ini', 'played.rikn=4242\n')
    z.writestr('saves/rikn/common/save/slot3.dta', 'rikn')
    z.writestr('saves/rikwa/common/save/slot7.dta', 'rikwa')
EOF2

# the guard: no --save, no root: the first thing that wants the pref path stops the run
"$BIN" --data "$D" --game rikwa --frames 10 2>"$T/log-guard" >/dev/null
code=$?
[ "$code" = 70 ] || fail "the guard: exit $code, not 70" guard
grep -q '^pref path asked: ' "$T/log-guard" || fail "the guard: no line" guard

# --save DIR: a run, a state, all data over the game, the launcher
run plain --save "$S" --game rikwa --frames 60
run state --save "$S" --game rikwa --frames 120 --state-save "$T/st.zip" --at-frame 100
grep -q '^state: saved at frame 100' "$T/log-state" || fail "no state saved" state
run all --save "$S" --game rikwa --frames 200 --drop-at 60 "$T/all.zip" yes
grep -q '^restart: rikwa starts again$' "$T/log-all" || fail "all data: no restart" all
[ "$(cat "$S/common/save/slot7.dta" 2>/dev/null)" = rikwa ] || { find "$T" -type f; fail "all data: rikwa's part is not in DIR"; }
[ "$(cat "$W/save-rikn/common/save/slot3.dta" 2>/dev/null)" = rikn ] || { find "$T" -type f; fail "all data: rikn's part is not beside DIR"; }
grep -q '^played.rikn=4242$' "$W/settings/settings.ini" 2>/dev/null || { find "$T" -type f; fail "all data: the settings are not beside DIR"; }
run launcher --save "$S" --frames 60 --launcher-drop "$T/st.zip" yes
grep -q '^state: loaded at frame 100 ' "$T/log-launcher" || fail "the launcher: the state not loaded" launcher

# BLOOMOO_SAVE_ROOT, no --save: the game's folder under it
R="$T/root"
BLOOMOO_SAVE_ROOT="$R" run root --game rikwa --frames 200 --drop-at 60 "$T/all.zip" yes
[ "$(cat "$R/save-rikwa/common/save/slot7.dta" 2>/dev/null)" = rikwa ] || { find "$T" -type f; fail "the root: rikwa's part is not under it"; }
[ -f "$R/settings/settings.ini" ] || fail "the root: no settings file under it"

# and the tripwire pref folder as it was: the same files, the same bytes, nothing added
( cd "$TRIPS" && find rebloomoo bloomoo -type f -exec shasum {} + | sort ) > "$T/trip.after"
cmp -s "$T/trip.before" "$T/trip.after" || { diff "$T/trip.before" "$T/trip.after"; fail "the tripwire pref folder changed"; }
echo "saveroot ok"
