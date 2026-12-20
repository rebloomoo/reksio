#!/bin/sh
# usage: launcherpack.sh DATA IMGS_DIR ROOT
# the launcher's files into DATA/launcher: arts and background as webp (lossless unless that comes
# out more than twice the size of q90), the font, an index. the cursor and the sounds are rikn's own
# (its hand, common/cursor.ann; the sounds its menu buttons play, przygoda.cnv SFXMENUON on the
# hover and SFXMENUCLICK on the click; the settings' gear, its options button common/ppmg_opcje.ann),
# named where they are stored. needs cwebp (brew install webp)
case "${1:-}" in
-h|--help)
    sed -n '2,7p' "$0" | sed 's/^# \{0,1\}//'
    exit 0 ;;
esac
set -e
DATA=$1
IMGS=$2
ROOT=$3
OUT="$DATA/launcher"
if [ ! -f "$IMGS/bg.jpg" ]; then
    echo "launcher images not found at $IMGS (expected bg.jpg and the box arts)." >&2
    echo "launcher-imgs is in the repository; for another folder run: LAUNCHER_IMGS=/path/to/launcher-imgs $0" >&2
    exit 1
fi
command -v cwebp >/dev/null || { echo "launcherpack: cwebp not found (brew install webp)" >&2; exit 1; }
GAMEINDEX="$DATA/rikn/index.txt"
[ -f "$GAMEINDEX" ] || { echo "launcherpack: no $GAMEINDEX, the cursors and hover sound come from rikn" >&2; exit 1; }
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
mkdir -p "$OUT"
CACHE="$ROOT/build/launchercache"
CODER=1  # goes up when what comes out of image() changes
mkdir -p "$CACHE"
INDEX="$T/index.txt"
: > "$INDEX"
row() {  # logical stored
    size=$(wc -c < "$DATA/$2" | tr -d ' ')
    hash=$(shasum "$DATA/$2" | cut -c1-16)
    printf '%s\t%s\t%s\t%s\n' "$1" "$2" "$size" "$hash" >> "$INDEX"
}
# the source's middle in the shape w : h, as "x y w h" for cwebp -crop: cut, never stretched
artcut() {  # source w h
    sw=$(sips -g pixelWidth "$1" | awk '/pixelWidth/ {print $2}')
    sh=$(sips -g pixelHeight "$1" | awk '/pixelHeight/ {print $2}')
    if [ $((sw * $3)) -gt $((sh * $2)) ]; then cw=$((sh * $2 / $3)); ch=$sh; else cw=$sw; ch=$((sw * $3 / $2)); fi
    echo "$(((sw - cw) / 2)) $(((sh - ch) / 2)) $cw $ch"
}
image() {  # source name w h
    # once per source and shape, in build/launchercache like the game's encoded images
    key=$(cat "$IMGS/$1" | shasum | cut -c1-16)-$3x$4-$CODER
    cached="$CACHE/$key.webp"
    if [ -f "$cached" ]; then
        cp "$cached" "$OUT/$2.webp"
        echo "launcher: $2 ${3}x$4 from the cache"
    else
        crop=$(artcut "$IMGS/$1" "$3" "$4")
        cwebp -quiet -lossless -z 9 -crop $crop -resize "$3" "$4" "$IMGS/$1" -o "$T/l.webp"
        cwebp -quiet -q 90 -m 6 -crop $crop -resize "$3" "$4" "$IMGS/$1" -o "$T/q.webp"
        l=$(wc -c < "$T/l.webp")
        q=$(wc -c < "$T/q.webp")
        if [ "$l" -gt $((q * 2)) ]; then cp "$T/q.webp" "$cached"; kind="q90"; else cp "$T/l.webp" "$cached"; kind="lossless"; fi
        cp "$cached" "$OUT/$2.webp"
        echo "launcher: $2 ${3}x$4 lossless $l q90 $q: $kind"
    fi
    row "$2.webp" "launcher/$2.webp"
}
# the box arts at the size they are drawn hovered (gamepicker.cpp)
for a in reksioiskarbpiratow reksioiufo reksioiczarodzieje reksioiwehikulczasu reksioikapitannemo reksioikreteswakcji; do
    image "$a.jpg" "$a" 156 218
done
image bg.jpg bg 800 600
cp "$ROOT/third_party/launcher-font/lato16.fnt" "$OUT/font.fnt"
row font.fnt launcher/font.fnt
stored() { awk -F '\t' -v want="$1" 'tolower($1) == want { print $2; exit }' "$GAMEINDEX"; }
row cursor.ann "$(stored common/cursor.ann)"
row hover.ogg "$(stored wavs/sfx_buton_m0n.wav)"
row click.ogg "$(stored wavs/sfx_buton_mclik.wav)"
row gear.ann "$(stored common/ppmg_opcje.ann)"
cp "$INDEX" "$OUT/index.txt"
