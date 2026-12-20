#!/bin/sh
# build.sh --release: a zip per platform this machine can build, and the web build for a static host, named
# rebloomoo-VERSION-COMMIT-PLATFORM.zip in build/release with a SHA256SUMS file; the archive's one top folder has the
# same name. each has the packed data inside and runs as it is unpacked.
#   tools/release.sh build [--only GAME] [--notest]   what build.sh --release runs
#   tools/release.sh check DIR                        the layout and the sums of a release folder
usage() {
    cat <<'TEXT'
usage: tools/release.sh build [--only GAME] [--notest]
       tools/release.sh check DIR
build: what ./build.sh --release runs. every platform this machine can build, one after the other,
each into build/release/rebloomoo-VERSION-COMMIT-PLATFORM.zip (linux: .tar.gz, which keeps the file
modes) whose one top folder is rebloomoo-VERSION-COMMIT-PLATFORM/, then build/release/SHA256SUMS and the
check below. nothing of the mac's own metadata goes in (no ._ files, extended attributes or resource
forks); the .app keeps its signature. a platform that cannot be built here is
named with what it lacks and left out; one that fails to build fails the run at the end.

  macos-arm64      ./build.sh --arch arm64 --zip (packs the data the desktop zips share): the .app
  macos-x86_64     ./build.sh --arch x86_64 --zip --nopack (its tests under rosetta): the .app
  windows-x86_64   ./build-windows.sh --nopack with llvm-mingw (msvcrt, so windows 7 sp1 needs
                   no update): MINGW_BIN or x86_64-w64-mingw32-clang on the PATH. an exe that imports
                   the universal crt (api-ms-win-crt-*, ucrtbase) fails the run
  linux-x86_64     ./build-linux.sh: on linux this machine's arch (linux-arm64 on arm); on macos
  linux-arm64      a cross-build of each arch whose debian 11 sysroot BLOOMOO_LINUX_SYSROOT_X86_64 /
                   BLOOMOO_LINUX_SYSROOT_ARM64 names (--nopack, no tests: nothing of it runs here). the
                   binary must ask for glibc's libraries and the loader only, no rpath, no path of this mac
  web              ./buildweb.sh, build/web/dist as the top folder: game.js, game.wasm, the threaded
                   pair, the page and the start packs; unpacked, tools/serve.py serves it (checked
                   on a free port of this machine)

check: every file of DIR is in its SHA256SUMS and the other way round, the sums are right, every name
is rebloomoo-VERSION-COMMIT-PLATFORM with one VERSION-COMMIT, each archive has one top folder of its own
name with its runner and data/ (TOP/NAME.app/Contents/MacOS/bloomoo and Contents/Resources/data,
TOP/NAME.exe and TOP/data, TOP/bloomoo and TOP/data, TOP/index.html, game.js, game.wasm and data/), and
no ._ or __MACOSX entry.

  --only GAME     only that game of games.tsv (as build.sh)
  --notest        no tests on any platform (also --no-tests)
  -h, --help      this text

environment:
  BLOOMOO_VERSION      the version in the names and the binaries (default: the VERSION.txt file, 1.0.0);
                       exported to every build, which cmake and tools/mkapp.sh take
  MINGW_BIN            llvm-mingw's bin folder, when it is not on the PATH
  BLOOMOO_LINUX_SYSROOT_X86_64, BLOOMOO_LINUX_SYSROOT_ARM64
                       macos: the debian 11 sysroots of the linux cross-builds (tools/linux-sysroot.py)
  WINE_RUN             a command put in front of the windows step, whose tests run under wine (a wine
                       slot wrapper, say)
  RELEASE_STEP_HOOK    a command run before each platform's step (one that waits for a quiet
                       machine, say); the step's name is its argument
  BLOOMOO_DEPS_DIR     the pinned source archives (default build/deps)
  JOBS                 as build.sh

examples:
  ./build.sh --release
  BLOOMOO_VERSION=1.1 MINGW_BIN=~/llvm-mingw/bin ./build.sh --release --notest
  sh tools/release.sh check build/release
TEXT
}
for a in "$@"; do
    case $a in -h|--help) usage; exit 0 ;; esac
done

# the names a release holds: rebloomoo-VERSION-COMMIT-PLATFORM.zip (.tar.gz for linux)
release_platform() {
    case $1 in
    rebloomoo-*-macos-arm64.zip) echo macos-arm64 ;;
    rebloomoo-*-macos-x86_64.zip) echo macos-x86_64 ;;
    rebloomoo-*-windows-x86_64.zip) echo windows-x86_64 ;;
    rebloomoo-*-windows-i686.zip) echo windows-i686 ;;
    rebloomoo-*-linux-x86_64.tar.gz) echo linux-x86_64 ;;
    rebloomoo-*-linux-arm64.tar.gz) echo linux-arm64 ;;
    rebloomoo-*-web.zip) echo web ;;
    *) return 1 ;;
    esac
}

# the archive's paths, one a line
release_list() {
    case $1 in
    *.zip) unzip -Z1 "$1" ;;
    *.tar.gz) tar -tzf "$1" | sed 's|^\./||' ;;
    esac
}

release_check() {
    dir=$1
    bad=0
    no() { echo "release check: $*" >&2; bad=1; }
    [ -f "$dir/SHA256SUMS" ] || { no "no $dir/SHA256SUMS"; return 1; }
    (cd "$dir" && shasum -a 256 -c SHA256SUMS >/dev/null 2>&1) || no "a sum in SHA256SUMS is wrong or its file is missing"
    listed=$(awk '{ sub(/^\*/, "", $2); print $2 }' "$dir/SHA256SUMS" | sort)
    have=$(cd "$dir" && ls -1 | grep -v '^SHA256SUMS$' | sort)
    [ "$listed" = "$have" ] || no "SHA256SUMS lists $(echo $listed) but the folder has $(echo $have)"
    [ -n "$have" ] || no "nothing in $dir"
    stem=
    for f in $have; do
        plat=$(release_platform "$f") || { no "$f: not rebloomoo-VERSION-COMMIT-PLATFORM"; continue; }
        case $f in *.tar.gz) ext=.tar.gz ;; *) ext=.zip ;; esac
        s=${f%-"$plat$ext"}
        case $s in rebloomoo-?*-?*) ;; *) no "$f: no version and commit in the name" ;; esac
        [ -z "$stem" ] || [ "$stem" = "$s" ] || no "$f: another version or commit than $stem"
        stem=$s
        paths=$(release_list "$dir/$f") || { no "$f: cannot be read"; continue; }
        top=${f%"$ext"}
        [ -z "$(echo "$paths" | grep -v "^$top\(/\|$\)")" ] || no "$f: an entry outside the top folder $top/"
        ! echo "$paths" | grep -q -e '\(^\|/\)\._' -e '\(^\|/\)__MACOSX\(/\|$\)' || no "$f: mac metadata (._ or __MACOSX entries)"
        # the patterns (basic regular expressions) each must have an entry of
        case $plat in
        macos-*) want="$top/[^/]*\.app/Contents/MacOS/bloomoo$ $top/[^/]*\.app/Contents/Resources/data/." ;;
        windows-*) want="$top/[^/]*\.exe$ $top/data/." ;;
        linux-*) want="$top/bloomoo$ $top/data/." ;;
        web) want="$top/index\.html$ $top/game\.js$ $top/game\.wasm$ $top/data/." ;;
        esac
        for w in $want; do
            echo "$paths" | grep -q "^$w" || no "$f: nothing like $w"
        done
    done
    return $bad
}

# a free tcp port of this machine
free_port() {
    python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])'
}

# the unpacked web zip under tools/serve.py: the page, the wasm with its type, a game's index
release_web_serve() {
    t=$(mktemp -d)
    unzip -q "$1" -d "$t" || { rm -rf "$t"; return 1; }
    top=$(basename "$1" .zip)
    port=$(free_port)
    python3 "$ROOT/tools/serve.py" "$port" "$t/$top" > "$t/serve.log" 2>&1 &
    pid=$!
    ok=1
    i=0
    until curl -s -o /dev/null "http://127.0.0.1:$port/" || [ $i -ge 50 ]; do sleep 0.2; i=$((i + 1)); done
    curl -s -f -o "$t/index.out" "http://127.0.0.1:$port/" && cmp -s "$t/index.out" "$t/$top/index.html" || { echo "web: the page is not served" >&2; ok=0; }
    type=$(curl -s -f -o /dev/null -w '%{content_type}' "http://127.0.0.1:$port/game.wasm") || type=
    [ "$type" = application/wasm ] || { echo "web: game.wasm served as '$type'" >&2; ok=0; }
    idx=$(cd "$t/$top" && ls data/*/index.txt 2>/dev/null | head -1)
    [ -n "$idx" ] && curl -s -f -o /dev/null "http://127.0.0.1:$port/$idx" || { echo "web: no game index served" >&2; ok=0; }
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    rm -rf "$t"
    [ $ok = 1 ]
}

# the exe needs only what windows 7 sp1 has: no universal crt
release_win_imports() {
    od=
    for c in "${MINGW_BIN:+$MINGW_BIN/}x86_64-w64-mingw32-objdump" llvm-objdump objdump; do
        command -v "$c" >/dev/null 2>&1 && { od=$c; break; }
    done
    [ -n "$od" ] || { echo "windows: no objdump to read the imports" >&2; return 1; }
    dlls=$("$od" -p "$1" | awk '/DLL Name:/ { print $3 }' | tr 'A-Z' 'a-z' | sort -u)
    echo "windows imports: $(echo $dlls)"
    if echo "$dlls" | grep -q -e '^api-ms-win-crt' -e '^ucrtbase'; then
        echo "windows: the exe imports the universal crt, windows 7 sp1 would need KB2999226 (an msvcrt llvm-mingw is wanted)" >&2
        return 1
    fi
    echo "$dlls" | grep -qx msvcrt.dll || { echo "windows: the exe does not import msvcrt.dll" >&2; return 1; }
}

# a linux binary made here: glibc's libraries and its loader only, no rpath, no path of this mac (checked by reading
# it; nothing of it runs on macos)
release_linux_elf() {
    re=
    for c in "${LLVM_BIN:+$LLVM_BIN/}llvm-readelf" /opt/homebrew/opt/llvm/bin/llvm-readelf llvm-readelf readelf; do
        command -v "$c" >/dev/null 2>&1 && { re=$c; break; }
    done
    [ -n "$re" ] || { echo "linux: no readelf to read the binary" >&2; return 1; }
    case $2 in x86_64) mach='.*X86-64' loader=/lib64/ld-linux-x86-64.so.2 ;; *) mach=AArch64 loader=/lib/ld-linux-aarch64.so.1 ;; esac
    "$re" -h "$1" | grep -q "Machine: *$mach" || { echo "linux $2: not an $mach binary" >&2; return 1; }
    "$re" -l "$1" | grep -q "interpreter: $loader\]" || { echo "linux $2: the loader is not $loader" >&2; return 1; }
    libs=$("$re" -d "$1" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p' | sort | tr '\n' ' ')
    echo "linux $2 libraries: $libs"
    for l in $libs; do
        case $l in libc.so.6|libm.so.6|libdl.so.2|libpthread.so.0|librt.so.1|ld-linux-*) ;;
        *) echo "linux $2: needs $l, not glibc's" >&2; return 1 ;;
        esac
    done
    ! "$re" -d "$1" | grep -q -e RPATH -e RUNPATH || { echo "linux $2: an rpath is left" >&2; return 1; }
    glibc=$("$re" --dyn-syms -W "$1" | grep -o 'GLIBC_[0-9.]*' | sort -u -t. -k2,2n -k3,3n | tail -1)
    echo "linux $2 newest glibc symbol: $glibc"
    if LC_ALL=C grep -a -q -e "$ROOT" -e "$HOME" "$1"; then
        echo "linux $2: a path of this mac is in the binary" >&2
        return 1
    fi
}

# OUT (a .zip or .tar.gz in the release folder) of SRC under one top folder named as OUT: SRC itself when it is an
# .app, else what is in SRC. no ._ files, .DS_Store, extended attributes or resource forks of the mac; ditto keeps
# the .app's signature (its _CodeSignature and the binaries' own), tar on macos leaves out the mac's user
release_pack() {
    out=$1
    src=$2
    case $out in *.tar.gz) top=$(basename "$out" .tar.gz) ;; *) top=$(basename "$out" .zip) ;; esac
    t=$(mktemp -d)
    mkdir "$t/$top"
    case $src in
    *.app) cp -cR "$src" "$t/$top/" 2>/dev/null || cp -R "$src" "$t/$top/" ;;
    *) cp -cR "$src/." "$t/$top/" 2>/dev/null || cp -R "$src/." "$t/$top/" ;;
    esac
    find "$t" \( -name .DS_Store -o -name '._*' \) -type f -delete
    rm -f "$out"
    case $out in
    *.tar.gz)
        if [ "$(uname -s)" = Darwin ]; then
            (cd "$t" && COPYFILE_DISABLE=1 tar --no-mac-metadata --no-xattrs --uid 0 --gid 0 --uname root --gname root -czf "$out" "$top")
        else
            (cd "$t" && tar -czf "$out" "$top")
        fi ;;
    *)
        case $src in
        *.app) (cd "$t" && ditto -c -k --norsrc --noextattr --noacl --keepParent "$top" "$out") ;;
        *) (cd "$t" && COPYFILE_DISABLE=1 zip -q -r -X "$out" "$top") ;;
        esac ;;
    esac
    rc=$?
    rm -rf "$t"
    return $rc
}

# the folder a build staged: the one under DIR that holds FILE (an exe, bloomoo)
staged() { for f in "$1"/*/$2; do [ -f "$f" ] && { dirname "$f"; return 0; }; done; return 1; }

# the unpacked .app is signed as the build made it
release_app_signed() {
    t=$(mktemp -d)
    ok=0
    (cd "$t" && unzip -q "$1") && app=$(ls -d "$t"/*/*.app | head -1) && codesign --verify --deep --strict "$app" && ok=1
    rm -rf "$t"
    [ $ok = 1 ] || { echo "macos: the unpacked .app of $(basename "$1") is not validly signed" >&2; return 1; }
}

release_build() {
    FLAGS=
    while [ $# -gt 0 ]; do
        case $1 in
        --only) [ $# -gt 1 ] || { echo "--only: which game?" >&2; return 1; }; FLAGS="$FLAGS --only $2"; shift ;;
        --only=*) FLAGS="$FLAGS --only ${1#--only=}" ;;
        --notest|--no-tests) FLAGS="$FLAGS --notest" ;;
        *) echo "release: unknown argument $1" >&2; return 1 ;;
        esac
        shift
    done
    VER=${BLOOMOO_VERSION:-$(cat "$ROOT/VERSION.txt")}
    export BLOOMOO_VERSION=$VER
    SHA=$(git -C "$ROOT" rev-parse --short=8 HEAD 2>/dev/null) || SHA=nogit
    [ -z "$(git -C "$ROOT" status --porcelain --untracked-files=no 2>/dev/null)" ] || SHA="$SHA-dirty"
    STEM="rebloomoo-$VER-$SHA"
    REL="$ROOT/build/release"
    rm -rf "${REL:?}"
    mkdir -p "$REL"
    export BLOOMOO_DEPS_DIR=${BLOOMOO_DEPS_DIR:-$ROOT/build/deps}
    MADE=
    SKIPPED=
    FAILED=
    made() { MADE="$MADE $1"; }
    skipped() { SKIPPED="$SKIPPED
  $1: $2"; echo "release: $1 left out: $2"; }
    failed() { FAILED="$FAILED $1"; echo "release: $1 failed" >&2; }
    step() { echo "release: $1"; [ -z "${RELEASE_STEP_HOOK:-}" ] || $RELEASE_STEP_HOOK "$1"; }
    # the desktop data is one pack for every desktop platform: made by the first build, cloned into the others
    PACKED=
    clone_data() {
        [ -n "$PACKED" ] || return 1
        rm -rf "${1:?}"
        mkdir -p "$(dirname "$1")"
        cp -cR "$PACKED" "$1" 2>/dev/null || cp -R "$PACKED" "$1"
    }

    if [ "$(uname -s)" = Darwin ]; then
        step macos-arm64
        # shellcheck disable=SC2086
        # --zip: the dependencies from source, as a release wants; the zip is made again here
        if NO_RUN=1 sh "$ROOT/build.sh" --arch arm64 --zip $FLAGS && rm -f "$ROOT/build/bloomoo-macos-arm64.zip" &&
            release_pack "$REL/$STEM-macos-arm64.zip" "$(ls -d "$ROOT"/build/mac-arm64/*.app | head -1)" &&
            release_app_signed "$REL/$STEM-macos-arm64.zip"; then
            made macos-arm64
            PACKED="$ROOT/build/mac-arm64/data"
        else
            failed macos-arm64
        fi
        if ! arch -x86_64 /usr/bin/true 2>/dev/null; then
            skipped macos-x86_64 "this mac runs no x86_64 binaries (softwareupdate --install-rosetta)"
        else
            step macos-x86_64
            set -- --arch x86_64 --zip
            clone_data "$ROOT/build/mac-x86_64/data" && set -- "$@" --nopack
            # shellcheck disable=SC2086
            if NO_RUN=1 sh "$ROOT/build.sh" "$@" $FLAGS && rm -f "$ROOT/build/bloomoo-macos-x86_64.zip" &&
                release_pack "$REL/$STEM-macos-x86_64.zip" "$(ls -d "$ROOT"/build/mac-x86_64/*.app | head -1)" &&
                release_app_signed "$REL/$STEM-macos-x86_64.zip"; then
                made macos-x86_64
                [ -n "$PACKED" ] || PACKED="$ROOT/build/mac-x86_64/data"
            else
                failed macos-x86_64
            fi
        fi
    else
        skipped macos "built on macos only"
    fi

    if command -v "${MINGW_BIN:+$MINGW_BIN/}x86_64-w64-mingw32-clang" >/dev/null 2>&1; then
        step windows-x86_64
        set --
        clone_data "$ROOT/build/windows-x86_64/data" && set -- --nopack
        host=
        [ ! -x "$ROOT/build/mac-arm64/assetpack" ] || host="$ROOT/build/mac-arm64"
        # shellcheck disable=SC2086
        if HOSTBUILD=${HOSTBUILD:-$host} BLOOMOO_MINGW=clang $WINE_RUN sh "$ROOT/build-windows.sh" "$@" $FLAGS &&
            release_win_imports "$ROOT/build/windows-x86_64/bloomoo.exe" &&
            release_pack "$REL/$STEM-windows-x86_64.zip" "$(staged "$ROOT/build/windows-x86_64" '*.exe')"; then
            made windows-x86_64
        else
            failed windows-x86_64
        fi
    else
        skipped windows-x86_64 "no llvm-mingw: x86_64-w64-mingw32-clang neither in MINGW_BIN nor on the PATH"
    fi

    if [ "$(uname -s)" = Linux ]; then
        la=$(uname -m)
        [ "$la" != aarch64 ] || la=arm64
        step "linux-$la"
        # shellcheck disable=SC2086
        if { clone_data "$ROOT/build/linux-$la/data" && sh "$ROOT/build-linux.sh" --nopack $FLAGS ||
            { [ -z "$PACKED" ] && sh "$ROOT/build-linux.sh" $FLAGS; }; } &&
            release_pack "$REL/$STEM-linux-$la.tar.gz" "$(staged "$ROOT/build/linux-$la" bloomoo)"; then
            made "linux-$la"
        else
            failed "linux-$la"
        fi
    else
        for la in x86_64 arm64; do
            case $la in x86_64) sr=${BLOOMOO_LINUX_SYSROOT_X86_64:-} ;; *) sr=${BLOOMOO_LINUX_SYSROOT_ARM64:-} ;; esac
            if [ -z "$sr" ]; then
                skipped "linux-$la" "no debian 11 sysroot named (BLOOMOO_LINUX_SYSROOT_$(echo $la | tr a-z A-Z))"
                continue
            fi
            step "linux-$la"
            set -- --arch "$la"
            clone_data "$ROOT/build/linux-$la/data" && set -- "$@" --nopack
            host=
            [ ! -x "$ROOT/build/mac-arm64/assetpack" ] || host="$ROOT/build/mac-arm64"
            # shellcheck disable=SC2086
            if HOSTBUILD=${HOSTBUILD:-$host} BLOOMOO_LINUX_SYSROOT=$sr sh "$ROOT/build-linux.sh" "$@" $FLAGS &&
                release_linux_elf "$ROOT/build/linux-$la/bloomoo" "$la" &&
                release_pack "$REL/$STEM-linux-$la.tar.gz" "$(staged "$ROOT/build/linux-$la" bloomoo)"; then
                made "linux-$la"
            else
                failed "linux-$la"
            fi
        done
    fi

    if command -v emcc >/dev/null 2>&1; then
        step web
        # shellcheck disable=SC2086
        if sh "$ROOT/buildweb.sh" $FLAGS; then
            if release_pack "$REL/$STEM-web.zip" "$ROOT/build/web/dist" && release_web_serve "$REL/$STEM-web.zip"; then made web; else rm -f "$REL/$STEM-web.zip"; failed web; fi
        else
            failed web
        fi
    else
        skipped web "no emscripten (emcc) on the PATH"
    fi

    (cd "$REL" && ls -1 | grep -v '^SHA256SUMS$' | xargs shasum -a 256 > SHA256SUMS)
    release_check "$REL" || FAILED="$FAILED check"
    echo "release $STEM in $REL"
    echo "made:${MADE:- nothing}"
    [ -z "$SKIPPED" ] || echo "left out:$SKIPPED"
    [ -z "$FAILED" ] || { echo "failed:$FAILED" >&2; return 1; }
}

case ${1:-} in
build)
    shift
    set -e
    ROOT=$(cd "$(dirname "$0")/.." && pwd)
    set +e
    release_build "$@"
    ;;
check)
    [ $# = 2 ] || { usage >&2; exit 1; }
    release_check "$2"
    ;;
*) usage >&2; exit 1 ;;
esac
