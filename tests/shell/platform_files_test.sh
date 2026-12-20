#!/bin/sh
# the windows and linux build files, as far as a machine without their toolchains can read them
case "${1:-}" in
-h|--help)
    cat <<'TEXT'
usage: tests/shell/platform_files_test.sh [CMAKE]
checks the windows and linux build files without their toolchains: the scripts' syntax and flags
(tools/desktopbuild.sh's functions on a made up folder), CMakePresets.json's presets, the toolchain
files read by cmake against stub compilers, the exe's resource script filled in. builds nothing.
ctest runs it as platform_files.

  -h, --help  this text

example:
  sh tests/shell/platform_files_test.sh
TEXT
    exit 0 ;;
esac
# its full path: the toolchain files are read with a PATH that has no compiler of ours
CMAKE=$(command -v "${1:-cmake}")
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
fails=0
fail() {
    echo "FAIL $*"
    fails=$((fails + 1))
}
same() { [ "$2" = "$3" ] || fail "$1: got '$2', wanted '$3'"; }

for f in build-windows.sh build-linux.sh tools/desktopbuild.sh; do
    sh -n "$ROOT/$f" || fail "$f: syntax"
done
# the flags build.sh has, in their help
for f in build-windows.sh build-linux.sh; do
    out=$(sh "$ROOT/$f" --help) || fail "$f --help"
    for want in --only --notest --no-tests --nopack --no-pack --zip WAVSND RIKN_DIR SKIP_TESTS; do
        echo "$out" | grep -q -e "$want" || fail "$f --help does not mention $want"
    done
done
sh "$ROOT/build-windows.sh" --help | grep -q -e '--arch' || fail "build-windows.sh --help does not mention --arch"

# the shared flags
flags() (
    . "$ROOT/tools/games.sh"
    . "$ROOT/tools/desktopbuild.sh"
    SELECTED=
    WANTED=
    desktop_args "$@" || exit 1
    games_all
    echo "$SELECTED|${SKIP_TESTS:-0}|${NOPACK:-0}|${ZIP:-0}|${ARCH:-}|$(printf '%s' "$REST" | tr '\n' ',')"
)
same "no flags" "$(SKIP_TESTS= NOPACK= flags)" "rikn rikwa riwc ric riu risp|0|0|0||"
same "all flags" "$(flags --only RIKWA --notest --nopack --zip --arch i686)" "rikwa|1|1|1|i686|"
same "long forms" "$(flags --only=riwc,rikn --no-tests --no-pack --arch=x86_64)" "rikn riwc|1|1|0|x86_64|"
same "the rest" "$(SKIP_TESTS= NOPACK= flags --frames 3 --zip)" "rikn rikwa riwc ric riu risp|0|0|1||--frames,3,"
(flags --only 2>/dev/null) && fail "--only with no game passed"
(flags --only nosuch 2>/dev/null) && fail "--only nosuch passed"
out=$(cd "$T" && sh "$ROOT/build-windows.sh" --arch arm 2>&1) && fail "build-windows.sh --arch arm passed"
echo "$out" | grep -q 'x86_64 or i686' || fail "build-windows.sh --arch arm: $out"
out=$(cd "$T" && sh "$ROOT/build-windows.sh" --bogus 2>&1) && fail "build-windows.sh --bogus passed"
echo "$out" | grep -q 'unknown argument: --bogus' || fail "build-windows.sh --bogus: $out"

# the folder that ships and its zip
(
    . "$ROOT/tools/desktopbuild.sh"
    mkdir -p "$T/data/rikn" "$T/b"
    echo index > "$T/data/rikn/index.txt"
    echo exe > "$T/b/bloomoo.exe"
    desktop_stage "$T/out/Reksio i Kretes" "$T/b/bloomoo.exe" "Reksio i Kretes.exe" "$T/data" || exit 1
    echo stale > "$T/out/Reksio i Kretes/old"
    desktop_stage "$T/out/Reksio i Kretes" "$T/b/bloomoo.exe" "Reksio i Kretes.exe" "$T/data" || exit 1
    [ "$(cd "$T/out/Reksio i Kretes" && find . -type f | sort | tr '\n' ' ')" = "./Reksio i Kretes.exe ./data/rikn/index.txt " ] || exit 1
    command -v zip >/dev/null && command -v unzip >/dev/null || exit 0
    desktop_zip "$T/out/Reksio i Kretes" "$T/z.zip" >/dev/null || exit 1
    [ "$(unzip -Z1 "$T/z.zip" | grep -v '/$' | sort | tr '\n' '|')" = "Reksio i Kretes/Reksio i Kretes.exe|Reksio i Kretes/data/rikn/index.txt|" ] || exit 1
) || fail "desktop_stage / desktop_zip"

# the presets cmake reads
presets=$(cd "$ROOT" && "$CMAKE" --list-presets 2>&1) || fail "cmake --list-presets: $presets"
for p in windows-x86_64 windows-i686 linux; do
    echo "$presets" | grep -q "\"$p\"" || fail "no preset $p in: $presets"
done
python3 - "$ROOT" <<'PY' || fail "CMakePresets.json: a toolchain file it names is missing"
import json, os, sys
root = sys.argv[1]
for p in json.load(open(os.path.join(root, "CMakePresets.json")))["configurePresets"]:
    t = p.get("toolchainFile")
    if t and not os.path.isfile(t.replace("${sourceDir}", root)):
        sys.exit(1)
PY

# the toolchain files against stub compilers: cmake reads them through and finds the tools by their names
for arch in x86_64 i686; do
    mkdir -p "$T/bin-$arch"
    for tool in clang clang++ windres; do
        printf '#!/bin/sh\nexit 0\n' > "$T/bin-$arch/$arch-w64-mingw32-$tool"
        chmod +x "$T/bin-$arch/$arch-w64-mingw32-$tool"
    done
    cat > "$T/read.cmake" <<TEXT
include("$ROOT/cmake/toolchains/mingw-$arch.cmake")
message("got \${CMAKE_SYSTEM_NAME} \${CMAKE_SYSTEM_PROCESSOR} \${CMAKE_C_COMPILER} \${CMAKE_CXX_COMPILER} \${CMAKE_RC_COMPILER}")
TEXT
    out=$(MINGW_BIN="$T/bin-$arch" PATH="/usr/bin:/bin" "$CMAKE" -P "$T/read.cmake" 2>&1) || fail "mingw-$arch.cmake: $out"
    want="got Windows $arch $T/bin-$arch/$arch-w64-mingw32-clang $T/bin-$arch/$arch-w64-mingw32-clang++ $T/bin-$arch/$arch-w64-mingw32-windres"
    echo "$out" | grep -qxF "$want" || fail "mingw-$arch.cmake: $out"
done
# without a toolchain it says which program is missing
out=$(MINGW_BIN="$T/none" PATH="/usr/bin:/bin" "$CMAKE" -P "$ROOT/cmake/toolchains/mingw-x86_64.cmake" 2>&1) && fail "mingw-x86_64.cmake passed with no compiler"
echo "$out" | grep -q 'x86_64-w64-mingw32-clang' || fail "mingw-x86_64.cmake with no compiler: $out"
out=$("$CMAKE" -P "$ROOT/cmake/toolchains/linux-clang.cmake" 2>&1) || fail "linux-clang.cmake: $out"

# the resource script filled in
cat > "$T/rc.cmake" <<TEXT
set(CMAKE_SOURCE_DIR "$ROOT")
set(BLOOMOO_ICO "$T/bloomoo.ico")
set(BLOOMOO_TITLE "Reksio")
set(BLOOMOO_VERSION "1.2")
set(BLOOMOO_RC_VERSION "1,2,0,0")
configure_file("$ROOT/cmake/windows/bloomoo.rc.in" "$T/bloomoo.rc" @ONLY)
TEXT
"$CMAKE" -P "$T/rc.cmake" || fail "bloomoo.rc.in"
grep -q '@' "$T/bloomoo.rc" && fail "bloomoo.rc: a variable left: $(grep '@' "$T/bloomoo.rc" | head -1)"
grep -q "^1 ICON \"$T/bloomoo.ico\"" "$T/bloomoo.rc" || fail "bloomoo.rc: no icon line"
grep -q '^FILEVERSION 1,2,0,0' "$T/bloomoo.rc" || fail "bloomoo.rc: no version"
[ -f "$ROOT/cmake/windows/bloomoo.manifest" ] || fail "no manifest"
if command -v xmllint >/dev/null; then
    xmllint --noout "$ROOT/cmake/windows/bloomoo.manifest" || fail "bloomoo.manifest: not xml"
fi

[ "$fails" = 0 ] && echo "platform_files_test ok"
exit "$fails"
