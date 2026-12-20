#!/bin/sh
# assetpack --move-shared spells each folder of shared/ one way, the way its indexes name it
case "${1:-}" in
-h|--help|'')
    cat <<'TEXT'
usage: tests/shell/moveshared_test.sh ASSETPACK
two made up games whose indexes name each other's files under Dane/Sub and dane/sub, and a shared/DANE an
earlier pack left: after assetpack --move-shared every stored name of both indexes is on the disk in exactly
that spelling (a listing, not a lookup: a case-blind disk finds any spelling), on a disk that folds case and
on one that does not. ctest runs it as moveshared.

  -h, --help  this text

example:
  sh tests/shell/moveshared_test.sh build/mac/assetpack
TEXT
    [ -n "${1:-}" ] && exit 0
    exit 2 ;;
esac
PACKER=$1
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
mkdir -p "$T/rikn/dane/sub" "$T/rikwa/Dane/Sub" "$T/shared/DANE"
printf a > "$T/rikwa/Dane/Sub/x.img"
printf b > "$T/rikn/dane/sub/y.img"
printf 'x.img\trikwa/Dane/Sub/x.img\t1\n' > "$T/rikn/index.txt"
printf 'y.img\trikn/dane/sub/y.img\t1\n' > "$T/rikwa/index.txt"
"$PACKER" --move-shared --dst "$T" --games rikn,rikwa > /dev/null || { echo "FAIL --move-shared"; exit 1; }
fails=0
for g in rikn rikwa; do
    stored=$(cut -f 2 "$T/$g/index.txt")
    case $stored in shared/*) ;; *) echo "FAIL $g: $stored is not in shared/"; fails=1 ;; esac
    # each part of the path as its folder lists it
    at=$T
    for part in $(echo "$stored" | tr / ' '); do
        ls "$at" | grep -q -x -F "$part" || { echo "FAIL $g: $stored: $at lists no $part"; fails=1; break; }
        at=$at/$part
    done
done
[ "$(dirname "$(cut -f 2 "$T/rikn/index.txt")")" = "$(dirname "$(cut -f 2 "$T/rikwa/index.txt")")" ] ||
    { echo "FAIL one folder under two spellings: $(cut -f 2 "$T/rikn/index.txt") $(cut -f 2 "$T/rikwa/index.txt")"; fails=1; }
[ $fails = 0 ] || exit 1
echo "moveshared ok"
