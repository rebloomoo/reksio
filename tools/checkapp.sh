#!/bin/sh
# checks an .app made by tools/mkapp.sh: layout, Info.plist, load paths, signature
# usage: tools/checkapp.sh <app> [--run]
#   --run also copies it to a folder with spaces in its name and starts it headless there, to
#   see it find its data inside the bundle, load only its own dylibs and leave the bundle alone
case "${1:-}" in
-h|--help)
    cat <<'EOF'
usage: tools/checkapp.sh APP [--run]
checks an .app made by tools/mkapp.sh: layout, Info.plist, load paths, signature. exits 1 when a
check fails.

  --run       also copy it to a folder with spaces in its name and start it headless there,
              to see it find its data in the bundle, load only its own dylibs and leave the
              bundle alone (this makes the save folder in ~/Library/Application Support/rebloomoo)
  -h, --help  this text

example:
  tools/checkapp.sh build/mac/Reksio.app --run
EOF
    exit 0 ;;
esac
APP=$1
RUN=$2
FAILS=0
ok() { echo "ok    $*"; }
bad() {
    echo "FAIL  $*"
    FAILS=$((FAILS + 1))
}
check() {
    local what=$1
    shift
    if "$@" >/dev/null 2>&1; then ok "$what"; else bad "$what"; fi
}

if [ ! -d "$APP" ]; then
    echo "usage: checkapp.sh <app> [--run]" >&2
    exit 1
fi
C="$APP/Contents"
PL="$C/Info.plist"
key() { plutil -extract "$1" raw -o - "$PL" 2>/dev/null; }

# layout
check "Info.plist is a valid plist" plutil -lint -s "$PL"
check "executable Contents/MacOS/bloomoo" test -x "$C/MacOS/bloomoo"
check "game data in Contents/Resources/data" test -d "$C/Resources/data"
# every game in the bundle has its index, and nothing of the windows installs came along
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
. "$ROOT/tools/games.sh"
GAMES_IN=
for id in $(games_ids); do
    sub=$(game_field "$id" data)
    [ -f "$C/Resources/data/$sub/index.txt" ] && GAMES_IN="$GAMES_IN $id"
done
GAMES_IN=${GAMES_IN# }
[ -n "$GAMES_IN" ] && ok "games in the bundle: $GAMES_IN" || bad "no game's index.txt in Contents/Resources/data"
JUNK=$(find "$C/Resources/data" \( -iname '*.exe' -o -iname '*.dll' -o -iname '*.glsl' -o -iname 'ddraw.ini' -o -iname 'shaders' -o -iname '*.sh' -o -iname '.DS_Store' -o -iname '*.wav' \) | head -5)
[ -z "$JUNK" ] && ok "no windows files, wavs or finder leftovers in the data" || bad "should not ship: $JUNK"
check "icon Contents/Resources/AppIcon.icns" test -s "$C/Resources/AppIcon.icns"
if [ -s "$C/Resources/AppIcon.icns" ]; then
    T=$(mktemp -d)
    check "icon converts back to a full iconset" sh -c "iconutil -c iconset -o '$T/a.iconset' '$C/Resources/AppIcon.icns' && test -f '$T/a.iconset/icon_512x512@2x.png' && test -f '$T/a.iconset/icon_16x16.png'"
    rm -rf "$T"
fi

# Info.plist
for k in CFBundleName CFBundleDisplayName CFBundleIdentifier CFBundleShortVersionString CFBundleVersion; do
    if [ -n "$(key $k)" ]; then ok "$k = $(key $k)"; else bad "$k missing"; fi
done
NAME=$(basename "$APP" .app)
[ "$(key CFBundleName)" = "$NAME" ] && ok "named $NAME" || bad "CFBundleName is not $NAME"
[ "$(key CFBundleExecutable)" = bloomoo ] && ok "CFBundleExecutable = bloomoo" || bad "CFBundleExecutable"
[ "$(key CFBundlePackageType)" = APPL ] && ok "CFBundlePackageType = APPL" || bad "CFBundlePackageType"
[ "$(key CFBundleIconFile)" = AppIcon ] && ok "CFBundleIconFile = AppIcon" || bad "CFBundleIconFile"
[ "$(key NSHighResolutionCapable)" = true ] && ok "NSHighResolutionCapable" || bad "NSHighResolutionCapable"
case $(key LSApplicationCategoryType) in
public.app-category.*games) ok "LSApplicationCategoryType = $(key LSApplicationCategoryType)" ;;
*) bad "LSApplicationCategoryType is not a game category" ;;
esac
# a game that asks for nothing: no usage descriptions (camera, microphone, ...)
USAGE=$(plutil -p "$PL" | grep -o '"NS[A-Za-z]*UsageDescription"' | tr '\n' ' ')
[ -z "$USAGE" ] && ok "no permission prompts in Info.plist" || bad "asks for permissions: $USAGE"
MIN=$(key LSMinimumSystemVersion)
[ -n "$MIN" ] && ok "LSMinimumSystemVersion = $MIN" || bad "LSMinimumSystemVersion missing"

# mach-o files: load paths, rpaths, minimum os, architectures
vnum() { echo "$1" | awk -F. '{ print $1 * 10000 + $2 * 100 + $3 }'; }
rpaths() { otool -l "$1" | awk '$1 == "cmd" { rp = ($2 == "LC_RPATH") } rp && $1 == "path" { print $2 }'; }
EXE="$C/MacOS/bloomoo"
ARCHS=$(lipo -archs "$EXE" 2>/dev/null)
ok "architectures: $ARCHS"
for f in "$EXE" "$C/Frameworks/"*; do
    [ -f "$f" ] || continue
    n=${f#"$C/"}
    bad_paths=$(otool -L "$f" | tail -n +2 | awk '{print $1}' | grep -v -e '^/usr/lib/' -e '^/System/Library/' -e '^@rpath/' -e '^@executable_path/' -e '^@loader_path/')
    [ -z "$bad_paths" ] && ok "$n: only system and bundled libraries" || bad "$n links outside the bundle: $bad_paths"
    for d in $(otool -L "$f" | tail -n +2 | awk '{print $1}' | grep '^@rpath/'); do
        [ -f "$C/Frameworks/${d#@rpath/}" ] || bad "$n: $d is not in Contents/Frameworks"
    done
    bad_rp=$(rpaths "$f" | grep -v -e '^@executable_path' -e '^@loader_path')
    [ -z "$bad_rp" ] && ok "$n: rpaths $(rpaths "$f" | tr '\n' ' ')" || bad "$n: rpath outside the bundle: $bad_rp"
    if otool -l "$f" | grep -q -e /opt/homebrew -e /usr/local; then bad "$n: still mentions /opt/homebrew or /usr/local"; fi
    m=$(vtool -show-build "$f" | awk '$1 == "minos" { print $2; exit }')
    if [ -n "$m" ] && [ -n "$MIN" ] && [ "$(vnum "$m")" -le "$(vnum "$MIN")" ]; then ok "$n: minos $m"; else bad "$n: minos $m is above LSMinimumSystemVersion $MIN"; fi
    for a in $ARCHS; do lipo -archs "$f" | tr ' ' '\n' | grep -qx "$a" || bad "$n: no $a slice"; done
done

# signature
if codesign --verify --deep --strict "$APP" 2>/dev/null; then ok "codesign --verify --deep --strict"; else
    bad "codesign --verify --deep --strict"
    codesign --verify --deep --strict --verbose=2 "$APP"
fi
ENT=$(codesign -d --entitlements - "$APP" 2>/dev/null | grep -c '<key>')
[ "$ENT" = 0 ] && ok "no entitlements" || bad "has entitlements"

if [ "$RUN" = --run ]; then
    T=$(mktemp -d)
    D="$T/some folder/with spaces"
    mkdir -p "$D"
    cp -cR "$APP" "$D/" 2>/dev/null || cp -R "$APP" "$D/"
    MOVED="$D/$(basename "$APP")"
    touch "$T/before"
    # started from an empty folder, so a data/ next to the cwd cannot be what it finds
    mkdir "$T/cwd"
    # the first game is what a headless run takes without --game
    FIRSTGAME=${GAMES_IN%% *}
    # a home of its own: the saves of whoever runs this stay out of it. the pref path is what this checks, so the
    # checks' guards are off for this run alone (ctest sets BLOOMOO_SAVE_ROOT and BLOOMOO_NOPREF)
    if (cd "$T/cwd" && env -u BLOOMOO_SAVE_ROOT -u BLOOMOO_NOPREF CFFIXED_USER_HOME="$T/home" DYLD_PRINT_LIBRARIES=1 "$MOVED/Contents/MacOS/bloomoo" --headless --frames 90 --shot 80 "$T/shot.png" >"$T/out.txt" 2>&1); then
        ok "moved app runs headless from $D"
    else
        bad "moved app failed to run"
        tail -20 "$T/out.txt"
    fi
    check "it drew a screen (--shot)" test -s "$T/shot.png"
    from_outside=$(grep '^dyld\[[0-9]*\]: /' "$T/out.txt" | sed 's/^dyld\[[0-9]*\]: //' | grep -v -e '^/usr/lib/' -e '^/System/' | grep -v -F "$MOVED")
    [ -z "$from_outside" ] && ok "every dylib came from the system or the bundle" || bad "loaded from elsewhere: $from_outside"
    # a build with sdl3 linked in (cmake's BLOOMOO_DEPS_FROM_SOURCE) has no dylib of it to load
    if otool -L "$EXE" | grep -q libSDL3; then
        grep -q -F "$MOVED/Contents/Frameworks/libSDL3" "$T/out.txt" && ok "sdl3 loaded from the bundle" || bad "sdl3 not loaded from the bundle"
    else
        ok "sdl3 is linked in"
    fi
    written=$(find "$MOVED" -newer "$T/before" -type f | head -5)
    [ -z "$written" ] && ok "nothing written inside the bundle" || bad "files written inside the bundle: $written"
    check "moved copy still verifies" codesign --verify --deep --strict "$MOVED"
    check "save folder Library/Application Support/rebloomoo/save-$FIRSTGAME exists" test -d "$T/home/Library/Application Support/rebloomoo/save-$FIRSTGAME"
    rm -rf "$T"
fi

if [ "$FAILS" -gt 0 ]; then
    echo "$FAILS check(s) failed"
    exit 1
fi
echo "all checks passed"
