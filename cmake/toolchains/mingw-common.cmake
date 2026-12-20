# windows with mingw-w64, from macos or linux: the part both architectures share (mingw-x86_64.cmake and
# mingw-i686.cmake set BLOOMOO_MINGW_ARCH and include this). llvm-mingw (clang, libc++: the compiler and the
# library of the macos and web builds) or gcc's mingw-w64; both name their tools <arch>-w64-mingw32-*.
# MINGW_BIN: the toolchain's bin folder when it is not on the PATH. built with homebrew mingw-w64 (gcc 16.2,
# ucrt), x86_64; llvm-mingw and i686 are not yet built
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR ${BLOOMOO_MINGW_ARCH})
set(BLOOMOO_MINGW_TRIPLE ${BLOOMOO_MINGW_ARCH}-w64-mingw32)

# BLOOMOO_MINGW (cache or environment): clang (llvm-mingw: clang, libc++, lld) or gcc (mingw-w64's gcc, libstdc++);
# unset: clang when it is there, else gcc
if(NOT DEFINED BLOOMOO_MINGW AND DEFINED ENV{BLOOMOO_MINGW})
  set(BLOOMOO_MINGW "$ENV{BLOOMOO_MINGW}")
endif()
set(BLOOMOO_MINGW "${BLOOMOO_MINGW}" CACHE STRING "the mingw compiler: clang, gcc, or empty for whichever is found")
if(BLOOMOO_MINGW STREQUAL "clang")
  set(_mingw_cc ${BLOOMOO_MINGW_TRIPLE}-clang)
  set(_mingw_cxx ${BLOOMOO_MINGW_TRIPLE}-clang++)
elseif(BLOOMOO_MINGW STREQUAL "gcc")
  set(_mingw_cc ${BLOOMOO_MINGW_TRIPLE}-gcc)
  set(_mingw_cxx ${BLOOMOO_MINGW_TRIPLE}-g++)
elseif(BLOOMOO_MINGW STREQUAL "")
  set(_mingw_cc ${BLOOMOO_MINGW_TRIPLE}-clang ${BLOOMOO_MINGW_TRIPLE}-gcc)
  set(_mingw_cxx ${BLOOMOO_MINGW_TRIPLE}-clang++ ${BLOOMOO_MINGW_TRIPLE}-g++)
else()
  message(FATAL_ERROR "BLOOMOO_MINGW: clang or gcc, not ${BLOOMOO_MINGW}")
endif()
# the choice reaches the try_compile projects too
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES BLOOMOO_MINGW)
find_program(CMAKE_C_COMPILER NAMES ${_mingw_cc} HINTS ENV MINGW_BIN REQUIRED)
find_program(CMAKE_CXX_COMPILER NAMES ${_mingw_cxx} HINTS ENV MINGW_BIN REQUIRED)
find_program(CMAKE_RC_COMPILER NAMES ${BLOOMOO_MINGW_TRIPLE}-windres HINTS ENV MINGW_BIN REQUIRED)

# headers and libraries from the toolchain and from what the build makes itself, never the host's
# (homebrew's sdl3 is a macos one); programs (cmake, python, node) from the host
get_filename_component(_mingw_bin "${CMAKE_C_COMPILER}" DIRECTORY)
get_filename_component(_mingw_root "${_mingw_bin}" DIRECTORY)
set(CMAKE_FIND_ROOT_PATH "${_mingw_root}/${BLOOMOO_MINGW_TRIPLE}" "${_mingw_root}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# the tests and tools run under wine when one is there (ctest, try_run)
find_program(BLOOMOO_WINE NAMES wine wine64)
if(BLOOMOO_WINE)
  set(CMAKE_CROSSCOMPILING_EMULATOR "${BLOOMOO_WINE}")
endif()
