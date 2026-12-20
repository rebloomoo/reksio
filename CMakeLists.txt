cmake_minimum_required(VERSION 3.24)
# not this mac's own version: homebrew's sdl3 is built for 15.0, nothing lower would run
# anyway. the .app's LSMinimumSystemVersion is the highest of the runner and the bundled
# dylibs (tools/mkapp.sh reads them)
if(CMAKE_HOST_APPLE AND NOT CMAKE_TOOLCHAIN_FILE)
  # an older build folder already holds this mac's version: build.sh passes it explicitly
  set(CMAKE_OSX_DEPLOYMENT_TARGET "15.0" CACHE STRING "oldest macos the runner supports")
endif()
project(bloomoo_re CXX C)
include(cmake/targetarch.cmake)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# no fused multiply-add anywhere, our code and every dependency built here (webp, opus, vorbis 1.0):
# the dlls are 32-bit x86 builds whose x87 and sse math never fuses, and neither do wasm and
# x86_64. clang's default (on) fuses a*b+c on arm64, a different rounding. the pragmas in the
# float-heavy files stay as well. tests/shell/nofma_test.py checks the objects for any that is left
if(NOT MSVC)
  add_compile_options(-ffp-contract=off)
endif()

# no path of the machine that builds it in what is built: opus's asserts put __FILE__ in the binary
if(NOT MSVC)
  add_compile_options("-ffile-prefix-map=${CMAKE_BINARY_DIR}/=" "-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=")
endif()

# gcc (the windows build's mingw-w64) reorders reads and writes through pointers of different types; the dll
# ports copy floats as their words (src/ode/ode_collision.cpp:250), which clang, the compiler of the macos and
# web builds, leaves in order
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  add_compile_options(-fno-strict-aliasing)
endif()

option(BLOOMOO_TESTS "build unit tests" ON)
option(BLOOMOO_TOOLS "build asset tools" ON)

option(BLOOMOO_WEB_THREADS "web: worker threads (needs a cross-origin isolated page)" OFF)
# the same code and flags as the single thread web build, run headless under node on a raw game
# folder for tools/webdiff.sh's trace comparison; never what buildweb.sh ships
option(BLOOMOO_WEB_NODE "web: the test build for node that tools/webdiff.sh runs" OFF)
# platform/lockcheck.h: the platform's mutexes say so when their holder takes them again, also in a release build
# (always on without NDEBUG)
option(BLOOMOO_LOCKCHECK "a mutex taken again by its holder aborts loudly" OFF)
if(BLOOMOO_LOCKCHECK)
  add_compile_definitions(BLOOMOO_LOCKCHECK=1)
endif()

if(EMSCRIPTEN)
  set(BLOOMOO_TESTS OFF)
  set(BLOOMOO_TOOLS OFF)
  set(PORT_FLAGS "--use-port=sdl3" "-sUSE_ZLIB=1" "-sUSE_OGG=1" "-sUSE_VORBIS=1")
  if(BLOOMOO_WEB_THREADS)
    list(APPEND PORT_FLAGS "-pthread")
  endif()
  add_compile_options(${PORT_FLAGS})
  add_link_options(${PORT_FLAGS})
endif()
# sdl3, zlib, ogg, vorbis, and where the pinned archives below come from
include(cmake/deps.cmake)

# libwebp, pinned: the packed img/ann frames are lossless webp (decode and demux in the game,
# encode and mux in assetpack). set FETCHCONTENT_SOURCE_DIR_LIBWEBP to build from a local copy
set(WEBP_BUILD_ANIM_UTILS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_CWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_DWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_GIF2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_IMG2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_VWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPINFO OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPMUX OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_LIBWEBPMUX ON CACHE BOOL "" FORCE)
set(WEBP_NEAR_LOSSLESS OFF CACHE BOOL "" FORCE)
bloomoo_dep_url(WEBP_URL libwebp-1.5.0.tar.gz https://github.com/webmproject/libwebp/archive/refs/tags/v1.5.0.tar.gz)
FetchContent_Declare(libwebp
  URL ${WEBP_URL}
  URL_HASH SHA256=668c9aba45565e24c27e17f7aaf7060a399f7f31dba6c97a044e1feacb930f37
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(libwebp)

# libopus, pinned: the packed sounds are ogg opus (decoded by the game itself, ogg parsed by
# hand; encoded by assetpack). set FETCHCONTENT_SOURCE_DIR_OPUS to build from a local copy
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
# no intrinsics: opus's neon code turns vmlaq_f32 into a fused vfmaq_f32 on arm64 by hand, which
# -ffp-contract=off does not stop. the plain c code is what every platform runs, the same rounding
set(OPUS_DISABLE_INTRINSICS ON CACHE BOOL "" FORCE)
if(EMSCRIPTEN)
  set(OPUS_STACK_PROTECTOR OFF CACHE BOOL "" FORCE)
  set(OPUS_FORTIFY_SOURCE OFF CACHE BOOL "" FORCE)
endif()
bloomoo_dep_url(OPUS_URL opus-1.5.2.tar.gz https://downloads.xiph.org/releases/opus/opus-1.5.2.tar.gz)
FetchContent_Declare(opus
  URL ${OPUS_URL}
  URL_HASH SHA256=65c1d2f78b9f2fb20082c38cbe47c951ad5839345876e46941612ee87f9a7ce1
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(opus)

# the games: games.tsv, one row each, turned into games_table.inc for src/platform/games.h.
# BLOOMOO_GAMES says which of them this build has (all that run by default, build.sh --only passes
# one): a file foo_<id>.cpp is compiled only when game <id> is. a row whose runs column is "no" is
# packed by the build scripts but never part of a build; "only" is built and packed only when named
# (build.sh --only), never by default, while its port is under way
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS games.tsv)
file(STRINGS games.tsv GAME_ROWS ENCODING UTF-8 REGEX "^[^#]")
set(GAME_IDS "")
set(GAME_RUNS "")
set(GAME_ONLY "")
foreach(row IN LISTS GAME_ROWS)
  string(REGEX REPLACE "\t.*" "" id "${row}")
  list(APPEND GAME_IDS ${id})
  if(row MATCHES "\tyes$")
    list(APPEND GAME_RUNS ${id})
  elseif(row MATCHES "\tonly$")
    list(APPEND GAME_ONLY ${id})
  endif()
endforeach()
# the cache keeps the list games.tsv gave at the first configure; when games.tsv later runs another set (a new
# game's row), a list nobody set (still the last default) follows it, else an existing build dir links without the
# new game's files. a list set on the command line (build.sh --only, -DBLOOMOO_GAMES=...) is kept
if(DEFINED CACHE{BLOOMOO_GAMES_FROM_TSV} AND "${BLOOMOO_GAMES}" STREQUAL "${BLOOMOO_GAMES_FROM_TSV}"
   AND NOT "${GAME_RUNS}" STREQUAL "${BLOOMOO_GAMES_FROM_TSV}")
  message(STATUS "games.tsv changed: BLOOMOO_GAMES ${BLOOMOO_GAMES} -> ${GAME_RUNS}")
  set(BLOOMOO_GAMES "${GAME_RUNS}" CACHE STRING "the games of this build, of games.tsv's ids" FORCE)
elseif(NOT DEFINED CACHE{BLOOMOO_GAMES_FROM_TSV} AND DEFINED CACHE{BLOOMOO_GAMES}
       AND NOT "${BLOOMOO_GAMES}" STREQUAL "${GAME_RUNS}")
  # a build dir from before this check: it cannot tell a stale default from a chosen list
  message(WARNING "BLOOMOO_GAMES is ${BLOOMOO_GAMES}, games.tsv runs ${GAME_RUNS}: pass -DBLOOMOO_GAMES=\"${GAME_RUNS}\" "
                  "once if the build dir only predates a games.tsv change")
endif()
set(BLOOMOO_GAMES "${GAME_RUNS}" CACHE STRING "the games of this build, of games.tsv's ids")
set(BLOOMOO_GAMES_FROM_TSV "${GAME_RUNS}" CACHE INTERNAL "games.tsv's running games at the last configure")
set(GAME_TABLE "")
foreach(row IN LISTS GAME_ROWS)
  string(REPLACE "\t" ";" c "${row}")
  list(LENGTH c n)
  if(NOT n EQUAL 10)
    message(FATAL_ERROR "games.tsv: 10 columns wanted in: ${row}")
  endif()
  list(GET c 0 id)
  list(GET c 1 title)
  list(GET c 2 short)
  list(GET c 3 data)
  list(GET c 4 folder)
  list(GET c 5 exe)
  list(GET c 6 websave)
  list(GET c 7 sounds)
  if(data STREQUAL ".")
    set(data "")
  endif()
  if(id IN_LIST BLOOMOO_GAMES)
    set(built 1)
  else()
    set(built 0)
  endif()
  string(APPEND GAME_TABLE "BLOOMOO_GAME(${id}, \"${title}\", \"${short}\", \"${data}\", \"${folder}\", \"${exe}\", \"${websave}\", \"${sounds}\", ${built})\n")
endforeach()
foreach(id IN LISTS BLOOMOO_GAMES)
  if(NOT id IN_LIST GAME_IDS)
    message(FATAL_ERROR "BLOOMOO_GAMES: ${id} is not in games.tsv")
  endif()
  if(NOT id IN_LIST GAME_RUNS AND NOT id IN_LIST GAME_ONLY)
    message(FATAL_ERROR "BLOOMOO_GAMES: ${id} does not run yet (games.tsv's runs column), only its data is packed")
  endif()
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/games_table.inc" CONTENT "${GAME_TABLE}" @ONLY)

file(GLOB_RECURSE CORE_SRC CONFIGURE_DEPENDS
  src/formats/*.cpp src/script/*.cpp src/objects/*.cpp src/engine/*.cpp
  src/gfx/*.cpp src/audio/*.cpp src/platform/*.cpp
  src/crt/*.cpp src/ode/*.cpp src/opcode/*.cpp src/sekai/*.cpp src/snddll/*.cpp src/world/*.cpp src/matrix/*.cpp)
# the games a file belongs to: the ids its name ends with, in game order (foo_riwc_ric.cpp: riwc and ric; the naming
# rule), none for code every game shares. a file is built when any of its games is
list(JOIN GAME_IDS "|" GAME_ID_ALT)
function(file_games path out)
  get_filename_component(n "${path}" NAME_WE)
  set(ids "")
  while(n MATCHES "_(${GAME_ID_ALT})$")
    list(PREPEND ids "${CMAKE_MATCH_1}")
    string(REGEX REPLACE "_(${GAME_ID_ALT})$" "" n "${n}")
  endwhile()
  set(${out} "${ids}" PARENT_SCOPE)
endfunction()
set(KEPT_SRC "")
set(GAME_FILES_LEFT "")
foreach(f IN LISTS CORE_SRC)
  file_games("${f}" ids)
  set(keep TRUE)
  if(ids)
    set(keep FALSE)
    foreach(id IN LISTS ids)
      if(id IN_LIST BLOOMOO_GAMES)
        set(keep TRUE)
      endif()
    endforeach()
  endif()
  if(keep)
    list(APPEND KEPT_SRC "${f}")
  else()
    list(APPEND GAME_FILES_LEFT "${f}")
  endif()
endforeach()
set(CORE_SRC ${KEPT_SRC})

# core library, no sdl main in here
add_library(bloomoo_core STATIC ${CORE_SRC})
target_include_directories(bloomoo_core PUBLIC src "${CMAKE_BINARY_DIR}/generated")
foreach(id IN LISTS BLOOMOO_GAMES)
  target_compile_definitions(bloomoo_core PRIVATE BLOOMOO_HAS_${id})
endforeach()
target_link_libraries(bloomoo_core PUBLIC webpdemux webp opus)
# the version, from the VERSION.txt file, its one place (tools/release.sh and tools/mkapp.sh read it too), or
# BLOOMOO_VERSION from the environment when that is set (release.sh exports it to every build it runs): the
# launcher's "v1.0.0" before its copyright and its window's title (gamepicker.cpp kLauncherVersion), the windows exe's
# resource (cmake/platform.cmake), the release zips' names. a plain variable: an old cache's or a -D's is not taken
if(NOT "$ENV{BLOOMOO_VERSION}" STREQUAL "")
  set(BLOOMOO_VERSION "$ENV{BLOOMOO_VERSION}")
else()
  file(STRINGS "${CMAKE_SOURCE_DIR}/VERSION.txt" BLOOMOO_VERSION LIMIT_COUNT 1)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/VERSION.txt")
set_property(SOURCE src/platform/gamepicker.cpp APPEND PROPERTY COMPILE_DEFINITIONS "BLOOMOO_VERSION_TEXT=\"${BLOOMOO_VERSION}\"")
# the tas movies' build line (platform/tas.cpp): the version and the commit the build was configured at
execute_process(COMMAND git rev-parse --short=8 HEAD WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE BLOOMOO_COMMIT
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT BLOOMOO_COMMIT)
  set(BLOOMOO_COMMIT "unknown")
endif()
set_property(SOURCE src/platform/tas.cpp APPEND PROPERTY COMPILE_DEFINITIONS "BLOOMOO_VERSION_TEXT=\"${BLOOMOO_VERSION}\"" "BLOOMOO_COMMIT_TEXT=\"${BLOOMOO_COMMIT}\"")
if(EMSCRIPTEN)
  target_link_libraries(bloomoo_core PUBLIC idbfs.js)
  if(BLOOMOO_WEB_NODE)
    target_compile_definitions(bloomoo_core PRIVATE BLOOMOO_WEB_RAWFS)
  endif()
else()
  target_link_libraries(bloomoo_core PUBLIC SDL3::SDL3 ZLIB::ZLIB dep_vorbisfile)
endif()
if(NOT MSVC)
  target_compile_options(bloomoo_core PRIVATE -Wall -Wextra -Wno-unused-parameter)
  # the ports of the dlls next to bloomoo.dll (Sekai.dll with its ode and opcode, World.dll, sndDLL.dll, xp msvcrt)
  # keep the x87's separate roundings: no fused multiply-add
  file(GLOB_RECURSE DLLPORT_SRC CONFIGURE_DEPENDS
    src/crt/*.cpp src/ode/*.cpp src/opcode/*.cpp src/sekai/*.cpp src/snddll/*.cpp src/world/*.cpp src/matrix/*.cpp)
  set_source_files_properties(${DLLPORT_SRC} PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
endif()

# the x87 nan build of the physics (sekai/num.h): Sekai.dll's code (src/ode, src/opcode, src/sekai) and the files that
# reach into one of its worlds compiled a second time with BLOOMOO_X87NAN, into the inline namespace x87nan. strict
# mode makes its worlds there; the default mode's are the plain build's
set(X87NAN_SRC "")
foreach(f IN LISTS CORE_SRC)
  if(f MATCHES "/src/(ode|opcode|sekai)/" AND NOT f MATCHES "/src/sekai/(host|num_plain)\\.cpp$")
    list(APPEND X87NAN_SRC "${f}")
  elseif(f MATCHES "/src/(world/sekai_link|objects/sekaistate_riwc|objects/world_state_riwc_ric)\\.cpp$")
    list(APPEND X87NAN_SRC "${f}")
  endif()
endforeach()
if(X87NAN_SRC)
  add_library(bloomoo_x87nan OBJECT ${X87NAN_SRC})
  target_include_directories(bloomoo_x87nan PRIVATE src "${CMAKE_BINARY_DIR}/generated")
  target_compile_definitions(bloomoo_x87nan PRIVATE BLOOMOO_X87NAN $<TARGET_PROPERTY:bloomoo_core,COMPILE_DEFINITIONS>)
  target_compile_options(bloomoo_x87nan PRIVATE $<TARGET_PROPERTY:bloomoo_core,COMPILE_OPTIONS>)
  target_link_libraries(bloomoo_x87nan PRIVATE webpdemux webp opus)
  if(EMSCRIPTEN)
    target_link_libraries(bloomoo_x87nan PRIVATE idbfs.js)
  else()
    target_link_libraries(bloomoo_x87nan PRIVATE SDL3::SDL3 ZLIB::ZLIB dep_vorbisfile)
  endif()
  if(NOT MSVC)
    # a printf of a wrapped number is a mistake, never a conversion
    # (non-pod-varargs is clang's: gcc, the mingw windows builds, has no such warning and refuses the option)
    target_compile_options(bloomoo_x87nan PRIVATE -Werror=format $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Werror=non-pod-varargs>)
  endif()
  target_sources(bloomoo_core PRIVATE $<TARGET_OBJECTS:bloomoo_x87nan>)
endif()

add_executable(bloomoo src/main.cpp)
target_link_libraries(bloomoo PRIVATE bloomoo_core)

if(EMSCRIPTEN)
  if(BLOOMOO_WEB_THREADS)
    # the decode workers plus one spare, started with the page
    set_target_properties(bloomoo PROPERTIES OUTPUT_NAME "game-mt" SUFFIX ".js")
    target_link_options(bloomoo PRIVATE "-sPTHREAD_POOL_SIZE=Module['noPool']?0:3")
  else()
    set_target_properties(bloomoo PROPERTIES OUTPUT_NAME "game" SUFFIX ".js")
  endif()
  target_link_options(bloomoo PRIVATE
    --emit-symbol-map -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=268435456 -sMAXIMUM_MEMORY=536870912 -sIMPORTED_MEMORY=1
    -sASYNCIFY=1 -sASYNCIFY_STACK_SIZE=4194304
    -sSTACK_SIZE=8388608 -sDEFAULT_PTHREAD_STACK_SIZE=1048576
    -sFETCH=1 -sFORCE_FILESYSTEM=1
    -sEXPORTED_RUNTIME_METHODS=FS,ENV,ccall,UTF8ToString
    --pre-js ${CMAKE_SOURCE_DIR}/web/present.js
    -lidbfs.js)
  if(BLOOMOO_WEB_NODE)
    target_link_options(bloomoo PRIVATE -sNODERAWFS=1 -sENVIRONMENT=node -sEXIT_RUNTIME=1
      "SHELL:--pre-js ${CMAKE_SOURCE_DIR}/web/webdiff_pre.js")
  else()
    target_link_options(bloomoo PRIVATE
      --extern-pre-js ${CMAKE_SOURCE_DIR}/web/instance_pre.js
      --extern-post-js ${CMAKE_SOURCE_DIR}/web/instance_post.js)
  endif()
  set_target_properties(bloomoo PROPERTIES LINK_DEPENDS "${CMAKE_SOURCE_DIR}/web/present.js;${CMAKE_SOURCE_DIR}/web/instance_pre.js;${CMAKE_SOURCE_DIR}/web/instance_post.js")
endif()

# libvorbis 1.0, pinned and patched: the decoder of rikn's wav.snd, bit for bit what setup.exe made of it
# (tools/setupvorbis), in assetpack and in the engine (a disc's or an original folder's wavs, platform/vfs.cpp).
# contraction must stay off, an fma rounds differently
bloomoo_dep_url(VORBIS10_URL libvorbis-1.0.tar.gz https://ftp.osuosl.org/pub/xiph/releases/vorbis/libvorbis-1.0.tar.gz)
FetchContent_Declare(libvorbis10
  URL ${VORBIS10_URL}
  URL_HASH SHA256=8ef7507c22aaddb9d99a4341c5b3e720932541f4b75b08f19fce473f054c620f
  PATCH_COMMAND patch -p1 -i ${CMAKE_SOURCE_DIR}/tools/setupvorbis/x87.patch
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(libvorbis10)
set(SETUPVORBIS_SRC tools/setupvorbis/setupvorbis.c)
foreach(f mdct smallft block envelope window lsp lpc analysis synthesis psy info floor1 floor0 res0
          mapping0 registry codebook sharedbook lookup bitrate vorbisfile)
  list(APPEND SETUPVORBIS_SRC ${libvorbis10_SOURCE_DIR}/lib/${f}.c)
endforeach()
add_library(setupvorbis STATIC ${SETUPVORBIS_SRC})
target_include_directories(setupvorbis PRIVATE ${libvorbis10_SOURCE_DIR}/include ${libvorbis10_SOURCE_DIR}/lib)
target_include_directories(setupvorbis PUBLIC tools/setupvorbis)
# windows has alloca in malloc.h, which os.h includes there. os.h's _WIN32 lines also make rint floor(x + 0.5),
# used by floor0's curve only (wav.snd's streams are floor1: the byte for byte check, wav_snd_decoder, runs on the mac)
if(NOT WIN32)
  target_compile_definitions(setupvorbis PRIVATE HAVE_ALLOCA_H)
endif()
target_compile_options(setupvorbis PRIVATE -std=gnu89 -w -ffp-contract=off -include ${CMAKE_SOURCE_DIR}/tools/setupvorbis/names.h)
if(EMSCRIPTEN)
  target_compile_options(setupvorbis PRIVATE -sUSE_OGG=1)
  target_link_libraries(setupvorbis PUBLIC m)
else()
  target_link_libraries(setupvorbis PUBLIC dep_ogg m)
endif()
target_link_libraries(bloomoo_core PUBLIC setupvorbis)


if(BLOOMOO_TOOLS)
  file(GLOB ASSETPACK_SRC CONFIGURE_DEPENDS tools/assetpack/*.cpp)
  add_executable(assetpack ${ASSETPACK_SRC})
  target_link_libraries(assetpack PRIVATE libwebpmux)
  target_include_directories(assetpack PRIVATE ${CMAKE_SOURCE_DIR})
  target_link_libraries(assetpack PRIVATE bloomoo_core dep_vorbisenc)
  # the decoder against the installed wavs, where both are at hand
  set(WAV_SND ${BLOOMOO_GAME_DIR}/../RiKN-Original/wavs/wav.snd)
  if(BLOOMOO_TESTS AND EXISTS ${WAV_SND})
    enable_testing()
    add_test(NAME wav_snd_decoder COMMAND assetpack --wav-snd-check ${WAV_SND} ${BLOOMOO_GAME_DIR}/wavs)
  endif()
  add_executable(mkicons tools/mkicons/main.cpp)
  target_include_directories(mkicons PRIVATE ${CMAKE_SOURCE_DIR})
  target_link_libraries(mkicons PRIVATE bloomoo_core)
endif()

if(BLOOMOO_TESTS)
  enable_testing()
  file(GLOB TEST_SRC CONFIGURE_DEPENDS tests/*.cpp)
  # the webp packer is tested as well: every game img/ann must come back from it bit for bit
  # and the opus coder: every sound must keep its wav's sample count
  # (compares the games' profiles: needs them both)
  if(NOT "rikn" IN_LIST BLOOMOO_GAMES OR NOT "rikwa" IN_LIST BLOOMOO_GAMES)
    list(FILTER TEST_SRC EXCLUDE REGEX "test_game_split\\.cpp$")
  endif()
  # a test of a running game left out of this build goes with it: one that names its row (gameRikn,
  # gameRikwa), its key ("rikwa": setGame, which a build without the row refuses) or includes one of
  # its _<id>.h headers, itself or through a tests/ header (rikwa's newton tests)
  foreach(id IN LISTS GAME_RUNS)
    if(NOT id IN_LIST BLOOMOO_GAMES)
      string(SUBSTRING "${id}" 0 1 head)
      string(SUBSTRING "${id}" 1 -1 tail)
      string(TOUPPER "${head}" head)
      set(game_headers "_${id}\\.h\"")
      file(GLOB TEST_HEADERS CONFIGURE_DEPENDS tests/*.h)
      foreach(h IN LISTS TEST_HEADERS)
        file(STRINGS "${h}" hits REGEX "#include \"[^\"]*_${id}\\.h\"")
        if(hits)
          get_filename_component(hname "${h}" NAME)
          string(REPLACE "." "\\." hname "${hname}")
          string(APPEND game_headers "|${hname}\"")
        endif()
      endforeach()
      foreach(src IN LISTS TEST_SRC)
        file(STRINGS "${src}" hits REGEX "game${head}${tail}[^a-zA-Z0-9_]|\"${id}\"|#include \"[^\"]*(${game_headers})")
        # a whole-dll port wave's tests (test_port_<id>_*.cpp) are that game's, whether or not they name it
        get_filename_component(tname "${src}" NAME)
        if(tname MATCHES "^test_port_${id}(_|\\.)")
          set(hits 1)
        endif()
        if(hits)
          list(REMOVE_ITEM TEST_SRC "${src}")
        endif()
      endforeach()
    endif()
  endforeach()
  add_executable(bloomoo_tests ${TEST_SRC} tools/assetpack/recode.cpp tools/assetpack/ogg.cpp tools/assetpack/soundmatch.cpp)
  target_include_directories(bloomoo_tests PRIVATE ${CMAKE_SOURCE_DIR})
  target_link_libraries(bloomoo_tests PRIVATE libwebpmux)
  target_include_directories(bloomoo_tests PRIVATE third_party/doctest)
  target_link_libraries(bloomoo_tests PRIVATE bloomoo_core)
  # the dll ports (src/ode, src/opcode, src/sekai, src/world, src/snddll, src/crt) build into bloomoo_core
  # through CORE_SRC's globs; the game reaches them through gameRiwc (objects/world_riwc_ric.cpp,
  # engine/snddll_riwc.cpp). their tests keep the x87's separate roundings as well
  if(NOT MSVC)
    file(GLOB RIWC_TEST_SRC CONFIGURE_DEPENDS tests/test_riwc_*.cpp)
    set_source_files_properties(${RIWC_TEST_SRC} PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
  endif()
  # the _<id>.cpp files of a game that does not run yet (games.tsv's runs column "no", or "only" and not
  # named for this build): only the tests build them, the game and the launcher do not know the game
  # a file left out of the core goes to the first of its games that is pending
  foreach(id IN LISTS GAME_IDS)
    if(NOT id IN_LIST GAME_RUNS AND NOT id IN_LIST BLOOMOO_GAMES)
      set(PENDING_SRC "")
      foreach(f IN LISTS GAME_FILES_LEFT)
        file_games("${f}" ids)
        set(first "")
        foreach(g IN LISTS ids)
          if(NOT first AND NOT g IN_LIST GAME_RUNS AND NOT g IN_LIST BLOOMOO_GAMES)
            set(first "${g}")
          endif()
        endforeach()
        if(first STREQUAL id)
          list(APPEND PENDING_SRC "${f}")
        endif()
      endforeach()
      if(PENDING_SRC)
        add_library(pending_${id} STATIC ${PENDING_SRC})
        target_link_libraries(pending_${id} PUBLIC bloomoo_core)
        if(NOT MSVC)
          target_compile_options(pending_${id} PRIVATE -Wall -Wextra -Wno-unused-parameter)
        endif()
        target_link_libraries(bloomoo_tests PRIVATE pending_${id})
      endif()
    endif()
  endforeach()
  # the self-extract test encodes a small ogg the package carries as ".wav"
  target_link_libraries(bloomoo_tests PRIVATE dep_vorbisenc)
  set(BLOOMOO_GAME_DIR "${CMAKE_SOURCE_DIR}/../RiKN-Patched" CACHE PATH "original game folder used by the tests")
  target_compile_definitions(bloomoo_tests PRIVATE BLOOMOO_GAME_DIR="${BLOOMOO_GAME_DIR}")
  # what build.sh stages there (assetpack runs after the tests, so a first build has none yet)
  target_compile_definitions(bloomoo_tests PRIVATE BLOOMOO_DATA_DIR="${CMAKE_BINARY_DIR}/data")
  target_compile_definitions(bloomoo_tests PRIVATE BLOOMOO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  # riwc's shipped data, read only (the .sek loader's tests)
  set(BLOOMOO_RIWC_DIR "${BLOOMOO_GAME_DIR}/../RiWC-Patched" CACHE PATH "RiWC-Patched, read by the riwc tests")
  target_compile_definitions(bloomoo_tests PRIVATE BLOOMOO_RIWC_DIR="${BLOOMOO_RIWC_DIR}")
  # the filters' reference pictures (scale.py's src.png and k_*.png); the test skips without them
  set(BLOOMOO_SCALECMP_DIR "${CMAKE_SOURCE_DIR}/../scalecmp" CACHE PATH "the scaling filters' reference pictures")
  target_compile_definitions(bloomoo_tests PRIVATE BLOOMOO_SCALECMP_DIR="${BLOOMOO_SCALECMP_DIR}")
  # one ctest per test file so ctest -j spreads them over the cores (doctest's filter; run by hand
  # the binary still does them all in a row); the slowest file gets one per case. a test file's
  # tests keep one process, one after the other, as they share process wide state
  # ctest builds the test binary first: a build that left it out (build.sh --notest) must not run an old one
  add_test(NAME build_tests COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target bloomoo_tests)
  set_tests_properties(build_tests PROPERTIES FIXTURES_SETUP tests_binary)
  foreach(src IN LISTS TEST_SRC)
    get_filename_component(stem "${src}" NAME_WE)
    if(stem STREQUAL "main")
      continue()
    endif()
    if(stem STREQUAL "test_redraw_passes")
      add_test(NAME ${stem} COMMAND bloomoo_tests --source-file=*/${stem}.cpp "--test-case-exclude=redraw passes real game:*")
      foreach(run boot F7 scrolled TARGOWISKO EIFELTOWER)
        add_test(NAME ${stem}_${run} COMMAND bloomoo_tests "--test-case=redraw passes real game: ${run}*")
      endforeach()
    else()
      add_test(NAME ${stem} COMMAND bloomoo_tests --source-file=*/${stem}.cpp)
    endif()
  endforeach()
  get_property(_all_tests DIRECTORY PROPERTY TESTS)
  list(REMOVE_ITEM _all_tests build_tests)
  set_tests_properties(${_all_tests} PROPERTIES FIXTURES_REQUIRED tests_binary)
  # these check CXTimer's logic at single milliseconds: they run on wine's 1 ms GetTickCount (BLOOMOO_TICKSTEP_MS=1,
  # as the wine compares do); test_rispspeed checks the game's 15.625 ms steps
  foreach(t test_cov_behaviour test_cov_dynfilter test_cov_media test_cov_vars test_objects test_prov_engine
            test_risp_core test_risp_seq2 test_riwc_core test_timer50)
    if(TEST ${t})
      set_property(TEST ${t} APPEND PROPERTY ENVIRONMENT BLOOMOO_TICKSTEP_MS=1)
    endif()
  endforeach()
  # the web build's bundle parser and save zips (node) and tools/serve.py (python)
  find_program(NODE_EXE node)
  if(NODE_EXE)
    add_test(NAME web_bundle_parser COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/bundle_test.js)
    add_test(NAME web_bundle_loader COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/load_test.js)
    add_test(NAME web_net COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/net_test.js)
    add_test(NAME web_service_worker COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/sw_test.js)
    add_test(NAME web_inflate COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/inflate_test.js)
    add_test(NAME web_save_zip COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/saves_test.js)
    add_test(NAME web_save_migrate COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/savemigrate_test.js)
    add_test(NAME web_save_queue COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/savequeue_test.js)
    add_test(NAME web_memory COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/memory_test.js)
    add_test(NAME web_membar COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/membar_test.js)
    add_test(NAME web_splash COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/splash_test.js)
    add_test(NAME web_noswipe COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/noswipe_test.js)
    add_test(NAME web_launcher COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/launcher_test.js)
    add_test(NAME web_loading COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/loading_test.js)
    add_test(NAME web_present COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/present_test.js)
    add_test(NAME web_threads_rule COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/threads_rule_test.js)
    add_test(NAME web_tilemenu COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/tilemenu_test.js)
    add_test(NAME web_cachesize COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/cachesize_test.js)
    add_test(NAME web_disc COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/disc_test.js)
    # a save zip of the page read by the desktop's code and the other way round (test_savezip.cpp "across"); not
    # a web_ test: it needs the test binary, which buildweb.sh's web tests do not build
    add_test(NAME savezip_cross COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/savezip_cross_test.js $<TARGET_FILE:bloomoo_tests>)
    set_tests_properties(savezip_cross PROPERTIES FIXTURES_REQUIRED tests_binary)
    # a save state zip of the desktop's box read by the page's code and the other way round, its thumb with it
    # (test_stateslots.cpp "across")
    add_test(NAME statezip_cross COMMAND ${NODE_EXE} ${CMAKE_SOURCE_DIR}/tests/web/statezip_cross_test.js $<TARGET_FILE:bloomoo_tests>)
    set_tests_properties(statezip_cross PROPERTIES FIXTURES_REQUIRED tests_binary)
  endif()
  # no fused multiply-add left in the arm64 objects and static libraries this build compiled
  find_program(OBJDUMP_EXE NAMES llvm-objdump objdump)
  if(OBJDUMP_EXE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    add_test(NAME nofma COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/nofma_test.py ${CMAKE_BINARY_DIR} ${OBJDUMP_EXE})
    set_tests_properties(nofma PROPERTIES SKIP_RETURN_CODE 77 FIXTURES_REQUIRED tests_binary)
  endif()
  # --only and the game table as the build scripts read them
  add_test(NAME cnvpack_source COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/cnvpack_source_test.py ${CMAKE_BINARY_DIR}/data ${CMAKE_SOURCE_DIR})
  set_tests_properties(cnvpack_source PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME scriptscan COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/shell/scriptscan_test.py)
  # a save state's round trip on the script's own small game: saved, run on, loaded in a new
  # process, run on, trace and pictures the same
  add_test(NAME state_roundtrip COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo> --fixture --at 150 --frames 600)
  # g1b object model: the same on the scene of what scripts make and remove, at three save points
  foreach(at 30 48 110)
    add_test(NAME state_roundtrip_objects_${at} COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo> --fixture objects --at ${at} --frames 600)
  endforeach()
  # g1a collections
  add_test(NAME state_roundtrip_g1a COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo> --fixture coll --at 150 --frames 600)
  # g3 sound: the same on the sound fixture (sounds, a sequence, the music; the mixed samples are in the compare)
  add_test(NAME state_roundtrip_sound COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo> --fixture sound --at 200 --frames 600)
  # g2 graphics: the graphics fixture (animations mid event, clones, shared players, pixels changed in place) at
  # three save points
  foreach(at 150 400 900)
    add_test(NAME state_roundtrip_g2_${at} COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo>
             --fixture graphics --at ${at} --frames 600)
  endforeach()
  # g4 input ui: the fixture's UI scene saved with a button held (100), a key held in the edit box and a contact
  # (160), a hover after a click (230) and a drag under way (300)
  foreach(at 100 160 230 300)
    add_test(NAME state_roundtrip_ui_${at} COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo>
             --fixture ui --at ${at} --frames 400)
  endforeach()
  # w1 types: the fixture of the remaining types (PATTERN, SCROLL, PATH, the dynamic filters, VIRTUALGRAPHICSOBJECT,
  # GRBUFFER, CANVAS, MOVIE, a background written into) at three save points
  foreach(at 150 400 900)
    add_test(NAME state_roundtrip_types_${at} COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo>
             --fixture types --at ${at} --frames 600)
  endforeach()
  # w2 newton: rikwa's physics fixture (a world from a .ine file and from script calls) saved while the first ball
  # falls (50), between a body's end and the next one under its id (120) and with bodies at rest (300)
  if("rikwa" IN_LIST BLOOMOO_GAMES)
    foreach(at 50 120 300)
      add_test(NAME state_roundtrip_newton_${at} COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo>
               --fixture newton --at ${at} --frames 600)
    endforeach()
  endif()
  # w3 ode: the physics fixture (a WORLD of riwc on a trimesh floor: Sekai, its ode world, LINK records) saved before
  # the first push, between a push and the ball's swap, and after the ball was removed and added again
  if("riwc" IN_LIST BLOOMOO_GAMES)
    foreach(at 60 130 200)
      add_test(NAME state_roundtrip_ode_${at} COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo>
               --fixture ode --at ${at} --frames 600)
    endforeach()
  endif()
  # w4 web: a shown game's state holds the vblank pacing its loop runs on with
  add_test(NAME state_pacing COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/state_pacing_test.py $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(state_pacing PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME state_data COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/statedata_test.py $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(state_data PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  # a state loaded into the running game of its scene: the fresh load's game, the running game's pictures not decoded again
  add_test(NAME state_inplace COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/stateinplace_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(state_inplace PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  # w4 web: the page's stepped run on the desktop (--pass-step), the sound fixture: a line per pass, the mixed samples in it
  add_test(NAME state_roundtrip_passstep COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tools/stateroundtrip.py --bin $<TARGET_FILE:bloomoo>
           --fixture sound --at 600 --frames 1500 --pass-step)
  set_tests_properties(scriptscan PROPERTIES SKIP_RETURN_CODE 77)
  # tools/winetrace: physcmp's invalid runs and patch_dll's input gate, without wine
  add_test(NAME winetrace COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/winetrace_test.py)
  add_test(NAME winetrace_fast COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/winetrace_fast_test.py)
  add_test(NAME build_only COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/only_test.sh)
  add_test(NAME serve_cert COMMAND python3 ${CMAKE_SOURCE_DIR}/tests/shell/cert_test.py)
  add_test(NAME build_run COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/run_test.sh)
  add_test(NAME launcherpack COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/launcherpack_test.sh)
  set_tests_properties(launcherpack PROPERTIES SKIP_RETURN_CODE 77)
  # shared/ has each folder under one spelling, the indexes' (a disk that does not fold case finds them)
  if(BLOOMOO_TOOLS)
    add_test(NAME moveshared COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/moveshared_test.sh $<TARGET_FILE:assetpack>)
    # a repack takes away the folders of the game's that its stale deletes left empty, nothing outside its folder
    add_test(NAME stalefolder COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/stalefolder_test.sh $<TARGET_FILE:assetpack>)
  endif()
  # the launcher window draws (no window system needed)
  list(LENGTH BLOOMOO_GAMES GAMES_BUILT)
  # these pin behaviour per game, by naming the game or by assuming rikn's: the full build runs them
  if(NOT "rikn" IN_LIST BLOOMOO_GAMES OR NOT "rikwa" IN_LIST BLOOMOO_GAMES)
    # (those that name the missing game's row or key are not built at all, above)
    foreach(t test_cov_data test_cov_gfxtypes test_cov_media test_cov_scene test_cov_systypes test_gfx test_prov_render)
      if(TEST ${t})
        set_tests_properties(${t} PROPERTIES DISABLED TRUE)
      endif()
    endforeach()
  endif()
  # these assume rikn's row is the running one (the default game is the first one built), or compare a game with
  # rikn's row: a build without rikn (build.sh --only riwc, --only ric, --only risp) skips them. the list is what
  # --only riwc and --only ric failed on (2026-11-12, todosweep) and what --only risp added (risp-int: the row then
  # running is risp's, which these compare the other rows with); the rest of their cases run in the full build
  if(NOT "rikn" IN_LIST BLOOMOO_GAMES)
    foreach(t test_cov_animo test_audio test_btnfree test_collmon test_cov_behaviour test_cov_filter
              test_cov_font5 test_cov_graphics test_cov_input test_cov_interp test_cov_jpeg test_cov_np6 test_cov_np7
              test_cov_text test_crt_msvcr80 test_db test_formats test_kernels test_launcher test_objects
              test_port_riwc_builtins test_port_riwc_filters test_portwave4 test_portwave5 test_portwave6
              test_portwave9a test_portwave9c test_printer test_prov_engine test_prov_formats test_prov_script
              test_redraw_passes test_riknanimo test_riwc_core test_riwc_sweep1 test_riwcsweep2 test_script
              test_secondary test_webpframes test_collections test_cov_dynfilter test_fastforward test_hop
              test_imagefile_save test_keyuse test_portwave2 test_portwave8 test_portwave9 test_portwave9b
              test_risp_core2a test_risp_scene test_risp_scene2a test_risp_scene2b test_scene test_statehash)
      if(TEST ${t})
        set_tests_properties(${t} PROPERTIES DISABLED TRUE)
      endif()
    endforeach()
  endif()
  add_test(NAME launcher_shot COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/launcher_shot_test.sh $<TARGET_FILE:bloomoo> ${GAMES_BUILT} ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(launcher_shot PROPERTIES SKIP_RETURN_CODE 77)
  # the launcher's window and renderer go on as the game's (video.cpp traceWindow)
  add_test(NAME onewindow COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/onewindow_test.sh $<TARGET_FILE:bloomoo> ${GAMES_BUILT} ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(onewindow PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME loadsave_restart COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/loadsave_restart_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(loadsave_restart PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
  # a zip dropped on the window over a game and on the launcher, confirmed and cancelled (dropzip.h)
  add_test(NAME dropzip COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/dropzip_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(dropzip PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # a zip of a game's folder as a custom disc: --data game.zip, dropped on the launcher and over a game (dropzip.h)
  get_filename_component(GAMEZIP_PARENT "${BLOOMOO_GAME_DIR}" DIRECTORY)
  add_test(NAME gamezip COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/gamezip_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data ${GAMEZIP_PARENT})
  set_tests_properties(gamezip PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  # riu's PODKOPY reset: its board loop, 220 behaviours inside each other, the same with the tail hop and on a small stack
  if("riu" IN_LIST BLOOMOO_GAMES)
    add_test(NAME podkopy_reset COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/podkopy_reset_test.sh $<TARGET_FILE:bloomoo> ${GAMEZIP_PARENT}/RiU-piklib71)
    set_tests_properties(podkopy_reset PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
  endif()
  # a check's run never writes the user's application data: --save and BLOOMOO_SAVE_ROOT take every folder and the
  # settings, a run asking for the pref path stops (BLOOMOO_NOPREF)
  add_test(NAME saveroot COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/saveroot_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(saveroot PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # the game options box's save states: saved from the box, loaded after a new start, a refusal (gamebox.h)
  add_test(NAME statebox COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/statebox_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(statebox PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME loadflash COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/loadflash_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(loadflash PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  # the box's "exit to launcher": the game ends and the launcher starts again in the same process (gamebox.h)
  add_test(NAME tolauncher COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tolauncher_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tolauncher PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME taskeyframes COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/taskeyframes_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(taskeyframes PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  add_test(NAME tascursor COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tascursor_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tascursor PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  add_test(NAME tasaudio COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasaudio_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasaudio PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  # the music and the voices after a seek from a baked movie's keyframe, riu's dig level and each game's power-on
  add_test(NAME tasseekmusic COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasseekmusic_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasseekmusic PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  add_test(NAME tasperf COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasperf_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasperf PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  add_test(NAME tasreseek COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasreseek_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasreseek PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  add_test(NAME taslive COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/taslive_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(taslive PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  add_test(NAME tasrace COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasrace_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasrace PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  add_test(NAME launchertas COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/launchertas_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(launchertas PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # shift on "play tas recording..." (the launcher's, the box's; --tas-enhanced): enhanced forced for that run, the
  # movie and the settings untouched, a desync no error, the race's ghost enhanced too
  add_test(NAME tasenhanced COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasenhanced_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasenhanced PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  add_test(NAME rightmenu COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/rightmenu_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(rightmenu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # a movie's focus lines: the first focus off stops riwc's tick, focus on starts it, a focus on while active is nothing
  add_test(NAME tasfocus COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasfocus_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasfocus PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME taspointer COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/taspointer_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(taspointer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME tasseek COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasseek_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasseek PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME tasresume COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasresume_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasresume PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME tasplaykeys COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasplaykeys_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasplaykeys PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME taspointerhost COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/taspointerhost_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(taspointerhost PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME tasmidstart COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasmidstart_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasmidstart PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  add_test(NAME tasrelaunch COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/tasrelaunch_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(tasrelaunch PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  add_test(NAME statesaves COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/statesaves_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(statesaves PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  add_test(NAME statestrict COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/statestrict_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(statestrict PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # ric strict ARCADE: a loaded state keeps the objects' canvas marks, so its pictures and hits are the straight run's
  add_test(NAME state_arcade COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/statearcade_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(state_arcade PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # the debug overlay's right click menu: hide and show on an ANIMO, the game held while it is up (debugmenu.h)
  add_test(NAME debugmenu COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/debugmenu_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(debugmenu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  add_test(NAME escframe COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/escframe_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(escframe PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # the box up at the screen's pace, not the background's ten frames a second (launcher.h loopSleepMs)
  add_test(NAME escpace COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/escpace_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(escpace PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # escape in ric's magic with the mouse moving: no script's warp at the let go pointer, the box at the wand
  add_test(NAME magicesc COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/magicesc_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(magicesc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # every game packed from its start, and the scenes with World / Sekai / ODE (riwc) and Matrix (riu)
  add_test(NAME restart_same COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/restart_same_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data
           "rikn rikwa riwc ric riu risp riwc:NUREK riwc:SAMOCHODZIK riwc:TUNEL riwc:ARCADE riu:S44_511_PODKOP" 6000)
  set_tests_properties(restart_same PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  add_test(NAME playtime_kill COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/playtime_kill_test.sh $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data)
  set_tests_properties(playtime_kill PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 150)
  # rikwa's RTYPE: ten minutes of moves, shots and lost lives, malloc's bytes flat, the animations the pools cloned
  add_test(NAME heapbound_rtype COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/heapbound_test.py $<TARGET_FILE:bloomoo>
           ${BLOOMOO_GAME_DIR}/../RiKwA-Patched 36000)
  set_tests_properties(heapbound_rtype PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  # the games whose window's cursor is drawn into the picture (GameProfile::drawnCursor): there at a scripted move
  foreach(g IN ITEMS riu risp)
    if(g IN_LIST BLOOMOO_GAMES)
      add_test(NAME drawncursor_${g} COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/drawncursor_test.py $<TARGET_FILE:bloomoo> ${CMAKE_BINARY_DIR}/data ${g})
      set_tests_properties(drawncursor_${g} PROPERTIES SKIP_RETURN_CODE 77)
    endif()
  endforeach()
  # the .app tools/mkapp.sh makes (needs the packed data build.sh stages, skipped before)
  if(APPLE AND BLOOMOO_TOOLS)
    add_test(NAME mac_app_bundle COMMAND sh ${CMAKE_SOURCE_DIR}/tests/mac/app_test.sh
      $<TARGET_FILE:bloomoo> $<TARGET_FILE:mkicons> ${BLOOMOO_GAME_DIR} ${CMAKE_BINARY_DIR}/data)
    set_tests_properties(mac_app_bundle PROPERTIES SKIP_RETURN_CODE 77)
    # it looks for rikn's save folder
    if(NOT "rikn" IN_LIST BLOOMOO_GAMES)
      set_tests_properties(mac_app_bundle PROPERTIES DISABLED TRUE)
    endif()
  endif()
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME web_serve COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tests/web/serve_test.py)
    # picks a free port, closes it and starts the server there: nothing else may take one meanwhile
    set_tests_properties(web_serve PROPERTIES RESOURCE_LOCK free_port)
    if(TEST web_bundle_loader)
      set_tests_properties(web_bundle_loader PROPERTIES RESOURCE_LOCK free_port)
    endif()
  endif()
  # every scene of every game: what its scripts can load is in what the page fetches ahead for it (assetpack
  # --preload-check). on the packed data of the last build.sh (preload_<id>) and of the last buildweb.sh
  # (web_preload_<id>, with the web tests); skipped where there is none
  if(BLOOMOO_TOOLS)
    foreach(row IN LISTS GAME_ROWS)
      string(REPLACE "\t" ";" c "${row}")
      list(GET c 0 id)
      list(GET c 4 folder)
      foreach(where IN ITEMS "preload_${id};${CMAKE_BINARY_DIR}/data" "web_preload_${id};${CMAKE_SOURCE_DIR}/build/web/dist/data")
        list(GET where 0 t)
        list(GET where 1 data)
        add_test(NAME ${t} COMMAND assetpack --preload-check ${BLOOMOO_GAME_DIR}/../${folder} ${data} --game ${id})
        set_tests_properties(${t} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
      endforeach()
    endforeach()
  endif()
  # --help of every script and binary: exits 0 and touches nothing
  set(HELP_BINS $<TARGET_FILE:bloomoo> $<TARGET_FILE:bloomoo_tests>)
  if(BLOOMOO_TOOLS)
    list(APPEND HELP_BINS $<TARGET_FILE:assetpack> $<TARGET_FILE:mkicons>)
  endif()
  add_test(NAME help COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/help_test.sh ${HELP_BINS})
  set_tests_properties(help PROPERTIES TIMEOUT 120)
  # every test runs muted, each with a temp folder of its own: the tests name fixed folders under
  # the system's temp folder, which other tests, or another checkout's, would be writing to as well. none may write
  # the user's application data: its save folders, states and settings under a root of its own (BLOOMOO_SAVE_ROOT;
  # --save puts them beside its folder), and a run that still asks for the pref path stops (BLOOMOO_NOPREF)
  get_property(ALL_TESTS DIRECTORY PROPERTY TESTS)
  foreach(t IN LISTS ALL_TESTS)
    set(t_tmp "${CMAKE_BINARY_DIR}/testtmp/${t}")
    file(MAKE_DIRECTORY "${t_tmp}")
    set_property(TEST ${t} APPEND PROPERTY ENVIRONMENT "TMPDIR=${t_tmp}" "SDL_AUDIODRIVER=dummy" "SDL_AUDIO_DRIVER=dummy" "BLOOMOO_NOPREF=1"
      "BLOOMOO_SAVE_ROOT=${t_tmp}/saveroot")
    if(WIN32)
      # windows reads these two for its temp folder
      set_property(TEST ${t} APPEND PROPERTY ENVIRONMENT "TMP=${t_tmp}" "TEMP=${t_tmp}")
    endif()
    if(t MATCHES "^web_")
      set_property(TEST ${t} APPEND PROPERTY LABELS web)
    endif()
  endforeach()
endif()

# windows and linux: their link flags and resources, and the checks of their build files
include(cmake/platform.cmake)
