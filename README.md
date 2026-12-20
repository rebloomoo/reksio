# rebloomoo

## Download

Ready to play, with the games inside: [latest release](https://github.com/rebloomoo/rebloomoo/releases/latest). Take the
file whose name ends with your system, unpack it and start the game.

| system | file ends with | start |
|---|---|---|
| macOS, Apple silicon | `macos-arm64.zip` | `Reksio.app` |
| macOS, Intel | `macos-x86_64.zip` | `Reksio.app` |
| Windows 7 or later, 64 bit | `windows-x86_64.zip` | `Reksio.exe` |
| Linux x86_64 | `linux-x86_64.tar.gz` | `bloomoo` |
| Linux arm64 | `linux-arm64.tar.gz` | `bloomoo` |
| a web server of your own | `web.zip` | `index.html`, through the server |

macOS blocks the app on its first start, as it is not notarized: open System Settings, Privacy & Security, and click
Open Anyway.

## Pobieranie

Gotowe do grania, z grami w środku: [najnowsze wydanie](https://github.com/rebloomoo/rebloomoo/releases/latest). Pobierz
plik, którego nazwa kończy się tak jak Twój system, rozpakuj go i uruchom grę.

| system | końcówka nazwy pliku | uruchom |
|---|---|---|
| macOS, Apple silicon | `macos-arm64.zip` | `Reksio.app` |
| macOS, Intel | `macos-x86_64.zip` | `Reksio.app` |
| Windows 7 lub nowszy, 64 bity | `windows-x86_64.zip` | `Reksio.exe` |
| Linux x86_64 | `linux-x86_64.tar.gz` | `bloomoo` |
| Linux arm64 | `linux-arm64.tar.gz` | `bloomoo` |
| własny serwer WWW | `web.zip` | `index.html`, przez serwer |

macOS blokuje aplikację przy pierwszym uruchomieniu, bo nie jest notaryzowana: otwórz Ustawienia systemowe, Prywatność i
ochrona, i kliknij Otwórz mimo to.

## About

A reimplementation in C++20 and SDL3 of the engine behind six of Aidem Media's Reksio games. It runs on macOS,
Windows, Linux and in the browser.

| id | game | engine |
|---|---|---|
| `risp` | Reksio i Skarb Piratów (2002) | PIKLib 6.1 |
| `riu` | Reksio i UFO (2003) | PIKLIB 7.1 |
| `ric` | Reksio i Czarodzieje (2004) | PIKLIB 8 |
| `riwc` | Reksio i Wehikuł Czasu (2004) | BlooMoo |
| `rikn` | Reksio i Kapitan Nemo (2006) | BlooMoo |
| `rikwa` | Reksio i Kretes w Akcji (2007) | BlooMoo |

The original engine is a Windows dll that runs a script language of its own. Each game shipped its own version, and
this runner follows each one function by function, bugs included. The games' scripts run unmodified. One program holds
all six and starts with a launcher.

## Game folders

To build it yourself you need the original games, which are not in this repository. Put their folders next to it:

```
somewhere/
  rebloomoo/
  RiKN-Patched/      RiKwA-Patched/     RiWC-Patched/
  RiC-Patched/       RiU-piklib71/      RiSP-piklib61/
  RiKN-Original/wavs/wav.snd
```

If they are somewhere else, name them before building:

```bash
export G=/path/to/games
export RIKN_DIR=$G/RiKN-Patched RIKWA_DIR=$G/RiKwA-Patched RIWC_DIR=$G/RiWC-Patched
export RIC_DIR=$G/RiC-Patched RIU_DIR=$G/RiU-piklib71 RISP_DIR=$G/RiSP-piklib61
export WAVSND=$G/RiKN-Original/wavs/wav.snd
```

Every build packs the games' data into its result. To build fewer games, add `--only rikn` or `--only rikn,ric`.

## Building

All builds below run on a Mac. Tools:

```bash
brew install cmake pkgconf sdl3 libogg libvorbis webp brotli emscripten llvm lld mingw-w64
```

`--notest` skips the tests. Leave it out to run them. Every script has `--help`.

| target | command | result |
|---|---|---|
| macOS, build and play | `./build.sh` | starts the game |
| macOS arm64 | `NO_RUN=1 ./build.sh --arch arm64 --zip --notest` | `build/bloomoo-macos-arm64.zip` |
| macOS x86_64 | `NO_RUN=1 ./build.sh --arch x86_64 --zip --notest` | `build/bloomoo-macos-x86_64.zip` |
| Windows x86_64 | `./build-windows.sh --zip --notest` | `build/bloomoo-windows-x86_64.zip` |
| Linux x86_64 | `BLOOMOO_LINUX_SYSROOT=$SYS/sysroot-amd64 ./build-linux.sh --arch x86_64 --zip` | `build/bloomoo-linux-x86_64.tar.gz` |
| Linux arm64 | `BLOOMOO_LINUX_SYSROOT=$SYS/sysroot-arm64 ./build-linux.sh --arch arm64 --zip` | `build/bloomoo-linux-arm64.tar.gz` |
| web | `./buildweb.sh --notest` | `build/web/dist` |

- The x86_64 Mac build runs its tools under Rosetta on an Apple silicon Mac.
- For Windows 7 without updates, use an llvm-mingw that links `msvcrt` and name its `bin` folder in `MINGW_BIN`.
- The Linux builds need a Debian 11 sysroot, made once for each architecture with `tools/linux-sysroot.py` (`SYS` is the
  folder they are in). It checks signatures against the Debian 11 and apt.llvm.org keys named in `KEYRINGS`.
- On a Linux machine `./build-linux.sh --zip` builds for that machine, with clang, libc++ and lld on the `PATH`.

### Everything at once

```bash
export BLOOMOO_LINUX_SYSROOT_X86_64=$SYS/sysroot-amd64 BLOOMOO_LINUX_SYSROOT_ARM64=$SYS/sysroot-arm64
export MINGW_BIN=/path/to/llvm-mingw/bin
./build.sh --release --notest
```

This makes one archive per platform in `build/release/`, with `SHA256SUMS`. A platform whose tools are missing is named
and left out. The archives are too big for a git commit; attach them to a GitHub release.

```bash
gh release create v1.0.0 build/release/* --repo rebloomoo/rebloomoo --target main --title "rebloomoo 1.0.0" --notes "your notes"
```

## Rights

The games are by Aidem Media, © 2002-2007 Aidem Media/Boombit. `third_party/` and the libraries fetched by CMake keep
their own licences.
