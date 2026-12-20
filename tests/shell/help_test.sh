#!/bin/sh
# every script of the repository and the binaries given: --help and -h exit 0, print a usage, and
# do nothing. the tools a build would start are stubs that leave a mark, and the folder it runs in
# and its home have to stay empty. what the sources parse has to be in the text as well
case "${1:-}" in
-h|--help)
    cat <<'HELP'
usage: tests/shell/help_test.sh [BINARY...]
every script of the repository and the binaries given: --help and -h exit 0, print a usage, and do
nothing. what bloomoo, assetpack and the build scripts parse must be in their text too. ctest runs
it as help.

  -h, --help  this text

example:
  sh tests/shell/help_test.sh build/mac/bloomoo build/mac/assetpack build/mac/mkicons build/mac/bloomoo_tests
HELP
    exit 0 ;;
esac
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
fails=0
fail() {
    echo "FAIL $*"
    fails=$((fails + 1))
}

mkdir "$T/stubs" "$T/cwd" "$T/home"
for tool in cmake ctest emcmake wine wineserver iconutil codesign brotli openssl analyzeHeadless; do
    printf '#!/bin/sh\necho %s >> "%s/ran"\nexit 1\n' "$tool" "$T" > "$T/stubs/$tool"
    chmod +x "$T/stubs/$tool"
done

# runs "$@" --help and -h from the empty folder; the text stays in $T/out
check() {
    name=$1
    shift
    for flag in --help -h; do
        (cd "$T/cwd" && HOME="$T/home" PATH="$T/stubs:$PATH" GHIDRA="$T/nothing" \
            SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy "$@" "$flag") > "$T/out" 2>&1
        rc=$?
        [ "$rc" = 0 ] || { fail "$name $flag: exit $rc"; sed 's/^/  /' "$T/out" | head -5; }
        grep -q '^usage' "$T/out" || fail "$name $flag: no usage"
    done
    [ ! -e "$T/ran" ] || { fail "$name: started $(tr '\n' ' ' < "$T/ran")"; rm -f "$T/ran"; }
    left=$(find "$T/cwd" "$T/home" -mindepth 1 | head -3)
    [ -z "$left" ] || { fail "$name: left files behind: $left"; find "$T/cwd" "$T/home" -mindepth 1 -delete; }
}

# every flag of the list has to be in the text $T/out holds
mentions() {
    name=$1
    shift
    for want in "$@"; do
        grep -q -e "$want" "$T/out" || fail "$name --help does not mention $want"
    done
}

scripts=$(cd "$ROOT" && find build.sh buildweb.sh build-windows.sh build-linux.sh tools tests -type f \
    \( -name '*.sh' -o -name '*.py' -o -name '*.js' -o -name '*.mjs' \) | sort)
for f in $scripts; do
    case $f in
    *.py) command -v python3 >/dev/null && check "$f" python3 "$ROOT/$f" ;;
    *.js|*.mjs) command -v node >/dev/null && check "$f" node "$ROOT/$f" ;;
    *)
        case $(head -1 "$ROOT/$f") in
        *bash*) check "$f" bash "$ROOT/$f" ;;
        *) check "$f" sh "$ROOT/$f" ;;
        esac ;;
    esac
done

check build.sh sh "$ROOT/build.sh"
mentions build.sh --run --release --only --notest --no-tests WAVSND RIKN_DIR RIKWA_DIR NO_RUN SKIP_TESTS MACOS_MIN
check buildweb.sh sh "$ROOT/buildweb.sh"
mentions buildweb.sh --only --notest --no-tests --serve --https --debug WAVSND RIKN_DIR RIKWA_DIR SKIP_TESTS TITLE SHORT
check serve.py python3 "$ROOT/tools/serve.py"
mentions serve.py --https
check release.sh sh "$ROOT/tools/release.sh"
mentions release.sh build check SHA256SUMS BLOOMOO_VERSION MINGW_BIN WINE_RUN RELEASE_STEP_HOOK --only --notest
# anywhere among the arguments, nothing before it counts
out=$(cd "$T/cwd" && PATH="$T/stubs:$PATH" sh "$ROOT/build.sh" --only nosuch --help 2>&1) || fail "build.sh --only nosuch --help: $out"
out=$(cd "$T/cwd" && PATH="$T/stubs:$PATH" sh "$ROOT/build.sh" --release --help 2>&1) || fail "build.sh --release --help: $out"
out=$(cd "$T/cwd" && PATH="$T/stubs:$PATH" sh "$ROOT/buildweb.sh" --serve 1 --help 2>&1) || fail "buildweb.sh --serve 1 --help: $out"
[ ! -e "$T/ran" ] || fail "--help after other flags started $(cat "$T/ran")"

for bin in "$@"; do
    name=$(basename "$bin")
    check "$name" "$bin"
    case $name in
    bloomoo)
        # what the runner parses and what it reads from the environment
        wanted=$(grep -ho 'a == "--[a-z-]*"' "$ROOT/src/platform/app_main.cpp" | cut -d'"' -f2)
        mentions bloomoo $wanted -window -noframe -fullscreen
        # the overlay's modes (--overlay=NAME)
        modes=$(grep -ho 'a == "--overlay=[a-z]*"' "$ROOT/src/platform/app_main.cpp" | cut -d'"' -f2 | cut -d= -f2)
        mentions bloomoo $modes
        wanted=$(cd "$ROOT" && grep -rho 'getenv("BLOOMOO_[A-Z_]*")' src | cut -d'"' -f2 | sort -u)
        mentions bloomoo $wanted ;;
    assetpack)
        wanted=$(grep -ho '"--[a-z-]*"' "$ROOT/tools/assetpack/main.cpp" | tr -d '"' | sort -u | grep -v -e '^--help$' -e '^--every$')
        mentions assetpack $wanted --every ;;
    mkicons) mentions mkicons --iconset --ico ;;
    esac
done

[ "$fails" = 0 ] && echo "help_test ok"
exit "$fails"
