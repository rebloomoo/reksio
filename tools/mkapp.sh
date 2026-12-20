#!/bin/sh
# wraps the runner into a self contained macos .app: binary, non-system dylibs, icon, game data
# usage: tools/mkapp.sh <bloomoo binary> <data dir> <out .app> [AppIcon.icns] [arch]
# checked by tools/checkapp.sh
case "${1:-}" in
-h|--help)
    cat <<'EOF'
usage: tools/mkapp.sh BLOOMOO DATA_DIR OUT.app [AppIcon.icns] [ARCH]
wraps the runner into a self contained macos .app: the binary, its non-system dylibs, the icon
and the game data. an existing OUT.app is replaced. check the result with tools/checkapp.sh.
the app is of the binary's one architecture; with ARCH (arm64, x86_64) it must be that one. a
dylib it needs that has no such slice stops it.

  -h, --help  this text

environment:
  BLOOMOO_VERSION    CFBundleShortVersionString (default: the repository's VERSION.txt file)
  BLOOMOO_BUNDLE_ID  CFBundleIdentifier (default re.bloomoo.rikn)

example:
  tools/mkapp.sh build/mac/bloomoo build/mac/data "build/mac/Reksio.app" build/mac/AppIcon.icns
EOF
    exit 0 ;;
esac
set -e
BIN=$1
DATA=$2
APP=$3
ICON=$4
WANT=$5
NAME=$(basename "$APP" .app)
VERSION=${BLOOMOO_VERSION:-$(cat "$(dirname "$0")/../VERSION.txt")}
BUILDNUM=$(git -C "$(dirname "$0")" rev-list --count HEAD 2>/dev/null || echo 1)

if [ -z "$APP" ] || [ ! -f "$BIN" ] || [ ! -d "$DATA" ]; then
    echo "usage: mkapp.sh <bloomoo binary> <data dir> <out .app> [AppIcon.icns] [arch]" >&2
    exit 1
fi
ARCH=$(lipo -archs "$BIN")
case $ARCH in
*' '*) echo "mkapp: $BIN is universal ($ARCH), one architecture per app" >&2; exit 1 ;;
esac
if [ -n "$WANT" ] && [ "$ARCH" != "$WANT" ]; then
    echo "mkapp: $BIN is $ARCH, not $WANT" >&2
    exit 1
fi

# made from scratch each time, so no dylib from an older homebrew stays behind
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Frameworks" "$APP/Contents/Resources"
EXE="$APP/Contents/MacOS/bloomoo"
cp -f "$BIN" "$EXE"
chmod u+w "$EXE"
if [ -n "$ICON" ]; then cp -f "$ICON" "$APP/Contents/Resources/AppIcon.icns"; fi

# the packed data: copy-on-write clones on apfs, so this is cheap. sdl's base path inside a
# bundle is Contents/Resources, the runner looks for data/ there
cp -cR "$DATA" "$APP/Contents/Resources/data" 2>/dev/null || cp -R "$DATA" "$APP/Contents/Resources/data"

# install_name_tool, quiet about the signatures it breaks (all signed again at the end)
install_name_tool() {
    local out
    out=$(command install_name_tool "$@" 2>&1) || {
        echo "$out" >&2
        exit 1
    }
    echo "$out" | grep -v -e '^$' -e 'invalidate the code signature' >&2 || true
}
rpaths() { otool -l "$1" | awk '$1 == "cmd" { rp = ($2 == "LC_RPATH") } rp && $1 == "path" { print $2 }'; }
deps() { otool -L "$1" | tail -n +2 | awk '{print $1}' | grep -v -e '^/usr/lib/' -e '^/System/' -e '^@executable_path/' -e '^@loader_path/' || true; }
# where an @rpath/ name of $2 really is: its own rpaths first, then next to it
resolve() {
    local name dir r
    case $1 in
    @rpath/*)
        name=${1#@rpath/}
        dir=$(dirname "$2")
        for r in $(rpaths "$2") "$dir"; do
            r=$(echo "$r" | sed -e "s|@loader_path|$dir|" -e "s|@executable_path|$(dirname "$BIN")|")
            if [ -f "$r/$name" ]; then echo "$r/$name"; return; fi
        done
        echo "mkapp: cannot find $1 for $2" >&2
        exit 1
        ;;
    *) echo "$1" ;;
    esac
}

# non-system libraries, followed through their own dependencies; $1 the file to fix, $2
# where it came from (for its @rpath names)
fix() {
    local d src base
    for d in $(deps "$1"); do
        src=$(resolve "$d" "$2")
        base=$(basename "$src")
        if [ ! -f "$APP/Contents/Frameworks/$base" ]; then
            if ! lipo -archs "$src" | tr ' ' '\n' | grep -qx "$ARCH"; then
                echo "mkapp: $src has no $ARCH slice ($1 needs it)" >&2
                exit 1
            fi
            cp -f "$src" "$APP/Contents/Frameworks/$base"
            chmod u+w "$APP/Contents/Frameworks/$base"
            install_name_tool -id "@rpath/$base" "$APP/Contents/Frameworks/$base"
            for r in $(rpaths "$APP/Contents/Frameworks/$base"); do
                install_name_tool -delete_rpath "$r" "$APP/Contents/Frameworks/$base"
            done
            fix "$APP/Contents/Frameworks/$base" "$src"
        fi
        if [ "$d" != "@rpath/$base" ]; then install_name_tool -change "$d" "@rpath/$base" "$1"; fi
    done
}
fix "$EXE" "$BIN"
# only the bundle's own folder: a build machine path (/opt/homebrew/lib) would pick up
# whatever sdl is installed there instead of the one shipped
for r in $(rpaths "$EXE"); do install_name_tool -delete_rpath "$r" "$EXE"; done
# (dyld looks up a dylib's @rpath names through the executable's rpaths too)
install_name_tool -add_rpath "@executable_path/../Frameworks" "$EXE"

# the oldest macos everything in the bundle runs on
MINOS=$(for f in "$EXE" "$APP/Contents/Frameworks/"*.dylib; do
    [ -f "$f" ] && vtool -show-build "$f" | awk '$1 == "minos" { print $2 }'
done | awk -F. '{ v = $1 * 10000 + $2 * 100 + $3; if (v > best) { best = v; s = $0 } } END { print s }')
case $MINOS in *.*) ;; *) MINOS="$MINOS.0" ;; esac

ICONKEY=
if [ -n "$ICON" ]; then ICONKEY="<key>CFBundleIconFile</key><string>AppIcon</string>"; fi
cat >"$APP/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleName</key><string>$NAME</string>
	<key>CFBundleDisplayName</key><string>$NAME</string>
	<key>CFBundleIdentifier</key><string>${BLOOMOO_BUNDLE_ID:-re.bloomoo.rikn}</string>
	<key>CFBundleExecutable</key><string>bloomoo</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
	<key>CFBundleDevelopmentRegion</key><string>pl</string>
	<key>CFBundleShortVersionString</key><string>$VERSION</string>
	<key>CFBundleVersion</key><string>$BUILDNUM</string>
	$ICONKEY
	<key>LSMinimumSystemVersion</key><string>$MINOS</string>
	<key>LSApplicationCategoryType</key><string>public.app-category.adventure-games</string>
	<key>NSPrincipalClass</key><string>NSApplication</string>
	<key>NSHighResolutionCapable</key><true/>
	<key>NSSupportsAutomaticGraphicsSwitching</key><true/>
</dict>
</plist>
EOF
plutil -lint -s "$APP/Contents/Info.plist"

# install_name_tool breaks signatures: sign again, ad hoc, inside out (the dylibs, then the
# bundle, which signs the executable and seals the resources). no hardened runtime: it would
# turn on library validation, which ad hoc signed dylibs cannot pass
xattr -cr "$APP"
for f in "$APP/Contents/Frameworks/"*.dylib; do
    [ -f "$f" ] && codesign -f -s - --timestamp=none "$f"
done
codesign -f -s - --timestamp=none "$APP"
echo "made $APP (macos $MINOS, $ARCH)"
