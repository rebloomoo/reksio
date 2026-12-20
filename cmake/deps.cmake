# the libraries the runner and the tools link besides webp and opus: sdl3, zlib, ogg and vorbis 1.3.7
# (the game's vorbisfile, the tools' vorbisenc), behind the targets SDL3::SDL3, ZLIB::ZLIB, dep_ogg,
# dep_vorbisfile and dep_vorbisenc.
# BLOOMOO_DEPS_FROM_SOURCE off: the installed ones (find_package, pkg-config). on: the pinned sources,
# built static here with this build's flags, so the binaries load nothing but the system's own
# libraries; zlib stays the system's but on windows, which has none. any platform can turn it on
include(FetchContent)
option(BLOOMOO_DEPS_FROM_SOURCE "sdl3, ogg and vorbis built static from their pinned sources" OFF)
set(BLOOMOO_DEPS_DIR "${CMAKE_SOURCE_DIR}/build/deps" CACHE PATH "a folder of the pinned source archives, used before their urls")

# a pinned archive: the file in BLOOMOO_DEPS_DIR when it is there (no network then), else its url.
# the hash is checked either way
function(bloomoo_dep_url out file url)
  if(EXISTS "${BLOOMOO_DEPS_DIR}/${file}")
    set(${out} "${BLOOMOO_DEPS_DIR}/${file}" PARENT_SCOPE)
  else()
    set(${out} "${url}" PARENT_SCOPE)
  endif()
endfunction()

# the web build has them all as emscripten ports
if(EMSCRIPTEN)
  return()
endif()
if(BLOOMOO_DEPS_FROM_SOURCE AND (WIN32 OR (CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_NAME STREQUAL "Linux")))
  # windows has no zlib, the linux sysroot of the cross-build none of its own (and its deflate is then the windows
  # build's, 1.3.1). zlib's own cmake file renames zconf.h in its source folder and builds a dll too: only its sources are
  # taken (SOURCE_SUBDIR names a folder it does not have), the library is made here
  bloomoo_dep_url(ZLIB_URL zlib-1.3.1.tar.gz https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz)
  FetchContent_Declare(zlib_src
    URL ${ZLIB_URL}
    URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR none)
  FetchContent_MakeAvailable(zlib_src)
  set(ZLIB_SRC "")
  foreach(f adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil)
    list(APPEND ZLIB_SRC ${zlib_src_SOURCE_DIR}/${f}.c)
  endforeach()
  add_library(dep_zlib STATIC EXCLUDE_FROM_ALL ${ZLIB_SRC})
  target_include_directories(dep_zlib PUBLIC ${zlib_src_SOURCE_DIR})
  target_compile_options(dep_zlib PRIVATE -w)
  # what zlib's own configure finds on linux (gzlib's lseek)
  if(NOT WIN32)
    target_compile_definitions(dep_zlib PUBLIC Z_HAVE_UNISTD_H)
  endif()
  add_library(ZLIB::ZLIB ALIAS dep_zlib)
else()
  # linux: the build system's static zlib (zlib1g-dev's libz.a) inside the binary, so deflate's bytes (save zips,
  # screenshots) do not follow the zlib of the machine it runs on (zlib-ng on some)
  if(BLOOMOO_DEPS_FROM_SOURCE AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(ZLIB_USE_STATIC_LIBS ON)
  endif()
  find_package(ZLIB REQUIRED)
endif()
add_library(dep_ogg INTERFACE)
add_library(dep_vorbisfile INTERFACE)
add_library(dep_vorbisenc INTERFACE)
if(BLOOMOO_DEPS_FROM_SOURCE)
  # ogg's and vorbis's cmake files ask for a cmake older than cmake 4 still takes
  if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  endif()
  # ogg's own tests stay out of ctest
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  # the one library sdl would take from outside the system
  set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "" FORCE)
  # sdl's wayland driver generates its protocol code with the host's wayland-scanner: a cross-build from macos has
  # none, so the binary speaks x11 (xwayland on a wayland desktop)
  if(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(BLOOMOO_WAYLAND_SCANNER wayland-scanner NO_CMAKE_FIND_ROOT_PATH)
    if(NOT BLOOMOO_WAYLAND_SCANNER)
      message(STATUS "no wayland-scanner on this host: sdl without its wayland driver (x11 only)")
      set(SDL_WAYLAND OFF CACHE BOOL "" FORCE)
    endif()
    # the sysroot (tools/linux-sysroot.py) without libxtst-dev: sdl's x11 driver without xtest
    find_path(BLOOMOO_XTEST_H X11/extensions/XTest.h)
    if(NOT BLOOMOO_XTEST_H)
      message(STATUS "no X11/extensions/XTest.h in the sysroot: sdl without xtest")
      set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)
    endif()
  endif()
  bloomoo_dep_url(SDL3_URL SDL3-3.4.18.tar.gz https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz)
  FetchContent_Declare(SDL3
    URL ${SDL3_URL}
    URL_HASH SHA256=9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    EXCLUDE_FROM_ALL)
  # vorbis's find_package(Ogg) gets this one
  bloomoo_dep_url(OGG_URL libogg-1.3.5.tar.gz https://ftp.osuosl.org/pub/xiph/releases/ogg/libogg-1.3.5.tar.gz)
  FetchContent_Declare(Ogg
    URL ${OGG_URL}
    URL_HASH SHA256=0eb4b4b9420a0f51db142ba3f9c64b333f826532dc0f48c6410ae51f4799b664
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    EXCLUDE_FROM_ALL
    OVERRIDE_FIND_PACKAGE)
  bloomoo_dep_url(VORBIS_URL libvorbis-1.3.7.tar.xz https://ftp.osuosl.org/pub/xiph/releases/vorbis/libvorbis-1.3.7.tar.xz)
  FetchContent_Declare(libvorbis
    URL ${VORBIS_URL}
    URL_HASH SHA256=b33cc4934322bcbf6efcbacf49e3ca01aadbea4114ec9589d1b1e9d20f72954b
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(SDL3 Ogg libvorbis)
  target_link_libraries(dep_ogg INTERFACE ogg)
  target_link_libraries(dep_vorbisfile INTERFACE vorbisfile)
  target_link_libraries(dep_vorbisenc INTERFACE vorbisenc vorbis ogg)
else()
  find_package(SDL3 REQUIRED CONFIG)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(VORBIS REQUIRED IMPORTED_TARGET vorbisfile)
  target_link_libraries(dep_vorbisfile INTERFACE PkgConfig::VORBIS)
  if(BLOOMOO_TOOLS OR BLOOMOO_TESTS)
    pkg_check_modules(OGG REQUIRED IMPORTED_TARGET ogg)
    target_link_libraries(dep_ogg INTERFACE PkgConfig::OGG)
    pkg_check_modules(VORBISENC REQUIRED IMPORTED_TARGET vorbisenc vorbis ogg)
    target_link_libraries(dep_vorbisenc INTERFACE PkgConfig::VORBISENC)
  endif()
endif()
