#!/bin/sh
# a second tools/launcherpack.sh runs no encoder, also with the data folder gone; a changed source
# does. cwebp is a stand-in that counts its runs
case "${1:-}" in
-h|--help)
    echo "usage: sh tests/shell/launcherpack_test.sh"
    echo
    echo "tools/launcherpack.sh with a stand-in cwebp. no flags, no environment variables."
    exit 0 ;;
esac
set -e
here=$(cd "$(dirname "$0")/../.." && pwd)
command -v sips >/dev/null || exit 77
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/bin" "$T/imgs" "$T/root/third_party/launcher-font"
cat > "$T/bin/cwebp" <<STUB
#!/bin/sh
echo x >> "$T/runs"
while [ \$# -gt 0 ]; do [ "\$1" = -o ] && echo webp > "\$2"; shift; done
STUB
chmod +x "$T/bin/cwebp"
PATH="$T/bin:$PATH"
: > "$T/root/third_party/launcher-font/lato16.fnt"
# the smallest picture sips reads
printf '\211PNG\r\n\032\n\000\000\000\rIHDR\000\000\000\002\000\000\000\002\010\000\000\000\000\127\335\122\370\000\000\000\016IDATx\234c\140\140\000\002\000\000\011\000\001\013\347\002\235\000\000\000\000IEND\256B\140\202' > "$T/imgs/bg.jpg"
for a in reksioiskarbpiratow reksioiufo reksioiczarodzieje reksioiwehikulczasu reksioikapitannemo reksioikreteswakcji; do cp "$T/imgs/bg.jpg" "$T/imgs/$a.jpg"; echo "$a" >> "$T/imgs/$a.jpg"; done
data() {
    rm -rf "$T/data"
    mkdir -p "$T/data/rikn/common" "$T/data/rikn/wavs"
    : > "$T/data/rikn/common/cursor.ann"
    : > "$T/data/rikn/wavs/sfx_buton_m0n.ogg"
    printf 'click' > "$T/data/rikn/wavs/sfx_buton_mclik.ogg"
    printf 'common/cursor.ann\trikn/common/cursor.ann\t0\nwavs/sfx_buton_m0n.wav\trikn/wavs/sfx_buton_m0n.ogg\t0\nwavs/sfx_buton_mclik.wav\trikn/wavs/sfx_buton_mclik.ogg\t5\n' > "$T/data/rikn/index.txt"
}
pack() { sh "$here/tools/launcherpack.sh" "$T/data" "$T/imgs" "$T/root" > /dev/null; }
runs() { [ -f "$T/runs" ] && wc -l < "$T/runs" | tr -d ' ' || echo 0; }
data
pack
first=$(runs)
[ "$first" -eq 14 ] || { echo "first pack: $first encodes, not 14 (7 pictures, 2 tries each)"; exit 1; }
pack
[ "$(runs)" -eq "$first" ] || { echo "second pack encoded again"; exit 1; }
[ -s "$T/data/launcher/bg.webp" ] || { echo "no bg.webp"; exit 1; }
# the sounds: rikn's menu hover and click (przygoda.cnv SFXMENUON, SFXMENUCLICK), named where they are stored
grep -q '^hover.ogg	rikn/wavs/sfx_buton_m0n.ogg	0	' "$T/data/launcher/index.txt" || { echo "no hover.ogg row"; cat "$T/data/launcher/index.txt"; exit 1; }
grep -q '^click.ogg	rikn/wavs/sfx_buton_mclik.ogg	5	' "$T/data/launcher/index.txt" || { echo "no click.ogg row"; cat "$T/data/launcher/index.txt"; exit 1; }
data
pack
[ "$(runs)" -eq "$first" ] || { echo "encoded again with the data folder gone"; exit 1; }
[ -s "$T/data/launcher/bg.webp" ] || { echo "no bg.webp from the cache"; exit 1; }
printf ' ' >> "$T/imgs/bg.jpg"
pack
[ "$(runs)" -eq $((first + 2)) ] || { echo "a changed source: $(runs) encodes, not $((first + 2))"; exit 1; }
echo "launcherpack: ok"
