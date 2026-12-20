#!/bin/sh
# ctest: makes an .app the way build.sh does, under a path with spaces, then runs
# tools/checkapp.sh --run on it. skipped (77) until assetpack has made the packed data
# usage: app_test.sh <bloomoo> <mkicons> <game dir> <packed data dir>
case "${1:-}" in
-h|--help)
    cat <<'EOF'
usage: tests/mac/app_test.sh BLOOMOO MKICONS GAME_DIR DATA_DIR
makes an .app the way build.sh does under a path with spaces, then runs tools/checkapp.sh --run on
it. exits 77 (skipped) until assetpack has made the packed data. ctest runs it as mac_app_bundle.

  -h, --help  this text

example:
  sh tests/mac/app_test.sh build/mac/bloomoo build/mac/mkicons ../RiKN-Patched build/mac/data
EOF
    exit 0 ;;
esac
BIN=$1
MKICONS=$2
GAME=$3
DATA=$4
TOOLS="$(cd "$(dirname "$0")/../../tools" && pwd)"
if [ ! -f "$GAME/nemo.exe" ] || [ ! -f "$DATA/rikn/index.txt" ]; then
    echo "no game or packed data yet ($GAME, $DATA), skipped"
    exit 77
fi
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
W="$T/build dir"
mkdir -p "$W"
"$MKICONS" --iconset "$GAME/nemo.exe" "$W/AppIcon.iconset" >/dev/null || exit 1
iconutil -c icns -o "$W/AppIcon.icns" "$W/AppIcon.iconset" || exit 1
sh "$TOOLS/mkapp.sh" "$BIN" "$DATA" "$W/Reksio i Kapitan Nemo.app" "$W/AppIcon.icns" >/dev/null || exit 1
sh "$TOOLS/checkapp.sh" "$W/Reksio i Kapitan Nemo.app" --run
