#!/bin/sh
# tools/release.sh check on made up release folders: a right one passes, and each kind of fault fails it (a
# wrong sum, a file not listed, a listed file gone, a name not of the pattern, two commits, an archive
# without its runner or data). then build/release itself, when a ./build.sh --release left one
case "${1:-}" in
-h|--help)
    cat <<'HELP'
usage: tests/shell/release_test.sh [ROOT]
tools/release.sh check on made up release folders: a right one passes, each kind of fault fails;
then ROOT/build/release when ./build.sh --release made one (ROOT: the repository by default).
ctest runs it as release_files.

  -h, --help  this text

example:
  sh tests/shell/release_test.sh
HELP
    exit 0 ;;
esac
ROOT=${1:-$(cd "$(dirname "$0")/../.." && pwd)}
R="$ROOT/tools/release.sh"
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
fails=0
fail() {
    echo "FAIL $*"
    fails=$((fails + 1))
}

# a right release in $T/$1: one archive per platform, each with one top folder of its own name and the files it
# must have. $T/src-$1/PLATFORM holds each archive's top folder, for the cases below to change and pack again
stem=rebloomoo-1.0.0-abc12345
pack() {
    # pack CASE PLATFORM: $T/src-CASE/PLATFORM/<its top> into $T/CASE/<top>.zip (.tar.gz for linux)
    top=$(ls "$T/src-$1/$2")
    rm -f "$T/$1/$top.zip" "$T/$1/$top.tar.gz"
    case $2 in
    linux-*) tar -C "$T/src-$1/$2" -czf "$T/$1/$top.tar.gz" "$top" ;;
    *) (cd "$T/src-$1/$2" && zip -q -r -X "$T/$1/$top.zip" "$top") ;;
    esac
}
make_good() {
    d="$T/$1"
    s="$T/src-$1"
    rm -rf "$d" "$s"
    mkdir -p "$d"
    for a in arm64 x86_64; do
        top="$s/macos-$a/$stem-macos-$a"
        mkdir -p "$top/Reksio.app/Contents/MacOS" "$top/Reksio.app/Contents/Resources/data/rikn"
        echo x > "$top/Reksio.app/Contents/MacOS/bloomoo"
        echo x > "$top/Reksio.app/Contents/Resources/data/rikn/index.txt"
        pack "$1" "macos-$a"
    done
    top="$s/windows-x86_64/$stem-windows-x86_64"
    mkdir -p "$top/data/rikn"
    echo x > "$top/Reksio.exe"
    echo x > "$top/data/rikn/index.txt"
    pack "$1" windows-x86_64
    for a in x86_64 arm64; do
        top="$s/linux-$a/$stem-linux-$a"
        mkdir -p "$top/data/rikn"
        echo x > "$top/bloomoo"
        echo x > "$top/data/rikn/index.txt"
        pack "$1" "linux-$a"
    done
    top="$s/web/$stem-web"
    mkdir -p "$top/data/rikn"
    for f in index.html game.js game.wasm data/rikn/index.txt; do echo x > "$top/$f"; done
    pack "$1" web
    resum "$1"
}
resum() { (cd "$T/$1" && ls -1 | grep -v '^SHA256SUMS$' | xargs shasum -a 256 > SHA256SUMS); }
pass() { sh "$R" check "$T/$1" > "$T/out" 2>&1 || { fail "$2: refused"; sed 's/^/  /' "$T/out"; }; }
refuse() { sh "$R" check "$T/$1" > "$T/out" 2>&1 && fail "$2: passed"; }

make_good good
pass good "a right release"

make_good sum
echo y >> "$T/sum/$stem-web.zip"
refuse sum "a wrong sum"

make_good extra
echo x > "$T/extra/notes.txt"
refuse extra "a file SHA256SUMS does not list"

make_good gone
rm "$T/gone/$stem-web.zip"
refuse gone "a listed file gone"

make_good name
mv "$T/name/$stem-web.zip" "$T/name/rebloomoo-web.zip"
resum name
refuse name "a name without version and commit"

make_good old
mv "$T/old/$stem-web.zip" "$T/old/bloomoo-1.0.0-abc12345-web.zip"
resum old
refuse old "the old name bloomoo-"

make_good plat
mv "$T/plat/$stem-web.zip" "$T/plat/$stem-amiga.zip"
resum plat
refuse plat "a platform not known"

make_good two
mv "$T/two/$stem-web.zip" "$T/two/rebloomoo-1.0.0-def67890-web.zip"
resum two
refuse two "two commits"

make_good nodata
rm -rf "$T/src-nodata/windows-x86_64/$stem-windows-x86_64/data"
pack nodata windows-x86_64
resum nodata
refuse nodata "windows without data/"

make_good noexe
rm -f "$T/src-noexe/macos-arm64/$stem-macos-arm64/Reksio.app/Contents/MacOS/bloomoo"
pack noexe macos-arm64
resum noexe
refuse noexe "a .app without its runner"

make_good top
mv "$T/src-top/linux-arm64/$stem-linux-arm64" "$T/src-top/linux-arm64/Reksio"
rm -f "$T/top/$stem-linux-arm64.tar.gz"
tar -C "$T/src-top/linux-arm64" -czf "$T/top/$stem-linux-arm64.tar.gz" Reksio
resum top
refuse top "a top folder not of the archive's name"

make_good dot
echo x > "$T/src-dot/macos-x86_64/$stem-macos-x86_64/Reksio.app/Contents/._Info.plist"
pack dot macos-x86_64
resum dot
refuse dot "a ._ file"

make_good osx
mkdir -p "$T/src-osx/windows-x86_64/$stem-windows-x86_64/__MACOSX"
echo x > "$T/src-osx/windows-x86_64/$stem-windows-x86_64/__MACOSX/x"
pack osx windows-x86_64
resum osx
refuse osx "a __MACOSX folder"

mkdir "$T/empty"
refuse empty "no SHA256SUMS"

# the release ./build.sh --release left, if any
if [ -f "$ROOT/build/release/SHA256SUMS" ]; then
    sh "$R" check "$ROOT/build/release" || fail "build/release"
fi

[ "$fails" = 0 ] && echo "release_test ok"
exit "$fails"
