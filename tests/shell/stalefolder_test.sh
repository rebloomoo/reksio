#!/bin/sh
# assetpack's stale pass takes away a folder of the game's that its own deletes left empty, and nothing else
case "${1:-}" in
-h|--help|'')
    cat <<'TEXT'
usage: tests/shell/stalefolder_test.sh ASSETPACK
a made up riu folder packed, then stale files an older pack left put in its data folder (directX/sub/, beside a
kept file in dane/) and outside it (the data dir's top, another game's folder), an empty folder of its own too:
after a repack the folders it emptied are gone, the rest is as it was. ctest runs it as stalefolder.

  -h, --help  this text

example:
  sh tests/shell/stalefolder_test.sh build/mac/assetpack
TEXT
    [ -n "${1:-}" ] && exit 0
    exit 2 ;;
esac
PACKER=$1
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
mkdir -p "$T/src/dane" "$T/dst"
printf abc > "$T/src/dane/x.dat"
pack() { "$PACKER" --src "$T/src" --dst "$T/dst" --game riu --no-webp --jobs 1 > /dev/null || { echo "FAIL assetpack"; exit 1; }; }
pack
[ -f "$T/dst/riu/dane/x.dat" ] || { echo "FAIL first pack: no riu/dane/x.dat"; exit 1; }
# what an older pack left in riu/, an empty folder of riu's own, and files outside riu/
mkdir -p "$T/dst/riu/directX/sub" "$T/dst/riu/empty" "$T/dst/top" "$T/dst/rikn/old"
printf c > "$T/dst/riu/directX/sub/directx.cab"
printf c > "$T/dst/riu/directX/bda.cab"
printf c > "$T/dst/riu/dane/gone.dat"
printf c > "$T/dst/top/stale.dat"
printf c > "$T/dst/rikn/old/stale.dat"
pack
fails=0
for p in riu/directX/sub/directx.cab riu/directX/bda.cab riu/directX/sub riu/directX riu/dane/gone.dat; do
    [ -e "$T/dst/$p" ] && { echo "FAIL $p is still there"; fails=1; }
done
for p in riu riu/index.txt riu/dane/x.dat riu/empty top/stale.dat rikn/old/stale.dat; do
    [ -e "$T/dst/$p" ] || { echo "FAIL $p is gone"; fails=1; }
done
[ $fails = 0 ] || exit 1
echo "stalefolder ok"
