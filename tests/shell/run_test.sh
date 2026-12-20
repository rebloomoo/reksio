#!/bin/sh
# build.sh --run starts the last build and builds nothing, and says so when there is none
case "${1:-}" in
-h|--help)
    echo "usage: sh tests/shell/run_test.sh"
    echo
    echo "build.sh --run in a copy, with cmake as a stand-in that must not run. no flags, no environment variables."
    exit 0 ;;
esac
set -e
here=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/repo/tools" "$T/bin"
cp "$here/build.sh" "$T/repo/"
cp "$here/tools/games.sh" "$T/repo/tools/"
cp "$here/games.tsv" "$T/repo/"
printf '#!/bin/sh\necho ran > "%s/cmake-ran"\n' "$T" > "$T/bin/cmake"
chmod +x "$T/bin/cmake"
PATH="$T/bin:$PATH"
if sh "$T/repo/build.sh" --run > /dev/null 2> "$T/err"; then echo "--run with no build should fail"; exit 1; fi
grep -q 'nothing built' "$T/err" || { echo "no message: $(cat "$T/err")"; exit 1; }
mkdir -p "$T/repo/build/mac/X.app/Contents/MacOS"
printf '#!/bin/sh\necho "game $*"\n' > "$T/repo/build/mac/X.app/Contents/MacOS/bloomoo"
chmod +x "$T/repo/build/mac/X.app/Contents/MacOS/bloomoo"
out=$(sh "$T/repo/build.sh" --run --frames 3)
[ "$out" = "game --frames 3" ] || { echo "got: $out"; exit 1; }
[ ! -e "$T/cmake-ran" ] || { echo "--run built something"; exit 1; }
echo "run: ok"
