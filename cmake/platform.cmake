# what the windows and linux builds add to the targets CMakeLists.txt made, and the checks of the pieces they
# use that run on any host. nothing here changes the macos or the web build. windows x86_64 is built with
# mingw-w64 (gcc, or llvm-mingw's clang for msvcrt) and run under wine; linux is built on debian 11
if(WIN32)
  # windows 7's api level (winsock's inet_pton and WSAPoll are vista's); no min/max macros, no winsock 1
  target_compile_definitions(bloomoo_core PUBLIC _WIN32_WINNT=0x0601 WINVER=0x0601 NOMINMAX WIN32_LEAN_AND_MEAN)
  # objects/netio.cpp, engine/game_rikwa.cpp's SHGetSpecialFolderPathA, objects/system.cpp's GetUserNameA
  target_link_libraries(bloomoo_core PUBLIC ws2_32 shell32 advapi32)
  if(MINGW)
    # one exe with nothing of the toolchain beside it (libgcc, the c++ library, winpthread), no console
    # window, and the main thread's stack as large as macos's and the web's (8 mb; the default is 2)
    target_link_options(bloomoo PRIVATE -static -Wl,--stack,8388608)
    set_target_properties(bloomoo PROPERTIES WIN32_EXECUTABLE ON)
    # the test binary the same way, with its console; what its files take from posix is tests/win's
    if(TARGET bloomoo_tests)
      target_link_options(bloomoo_tests PRIVATE -static -Wl,--stack,8388608)
      target_include_directories(bloomoo_tests PRIVATE tests/win)
      target_compile_options(bloomoo_tests PRIVATE -include ${CMAKE_SOURCE_DIR}/tests/win/nofork.h)
    endif()
  endif()
  # the icon build-windows.sh made with the host's mkicons; without one the exe has windows' own
  set(BLOOMOO_ICO "" CACHE FILEPATH "the exe's icon (tools/mkicons --ico)")
  set(BLOOMOO_TITLE "Reksio" CACHE STRING "the exe's name in explorer")
  # BLOOMOO_VERSION: CMakeLists.txt (the VERSION.txt file), the one the launcher shows
  if(BLOOMOO_ICO)
    string(REGEX REPLACE "[^0-9.]" "" _v "${BLOOMOO_VERSION}.0.0.0")
    string(REPLACE "." ";" _v "${_v}")
    list(SUBLIST _v 0 4 _v)
    list(JOIN _v "," BLOOMOO_RC_VERSION)
    configure_file(cmake/windows/bloomoo.rc.in "${CMAKE_BINARY_DIR}/generated/bloomoo.rc" @ONLY)
    enable_language(RC)
    target_sources(bloomoo PRIVATE "${CMAKE_BINARY_DIR}/generated/bloomoo.rc")
  endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # the c++ library (clang takes -static-libstdc++ for libc++ too) and libgcc inside the binary; sdl (static,
  # cmake/deps.cmake) loads x11, wayland, alsa, pulseaudio and pipewire at run time, so none of them is a
  # dependency and no rpath is left. what stays: libc, libm, libdl, libpthread, librt (glibc's own)
  target_link_options(bloomoo PRIVATE -static-libgcc -static-libstdc++)
  set_target_properties(bloomoo PROPERTIES SKIP_BUILD_RPATH ON)
  # std::thread and sdl's own threads, dlopen for sdl's drivers (glibc before 2.34 keeps them apart)
  find_package(Threads REQUIRED)
  target_link_libraries(bloomoo_core PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
endif()

if(BLOOMOO_TESTS)
  # the windows icon mkicons makes (needs a game's exe, skipped without)
  if(BLOOMOO_TOOLS)
    add_test(NAME windows_ico COMMAND python3 -I ${CMAKE_SOURCE_DIR}/tests/shell/ico_test.py $<TARGET_FILE:mkicons> ${BLOOMOO_GAME_DIR})
    set_tests_properties(windows_ico PROPERTIES SKIP_RETURN_CODE 77)
  endif()
  # the toolchain files, the presets and the build scripts of the other platforms: read by cmake and sh, not run
  add_test(NAME platform_files COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/platform_files_test.sh ${CMAKE_COMMAND})
  # build.sh --release: the release folder's layout and SHA256SUMS (made up folders, then build/release when there)
  add_test(NAME release_files COMMAND sh ${CMAKE_SOURCE_DIR}/tests/shell/release_test.sh ${CMAKE_SOURCE_DIR})
  set_tests_properties(release_files PROPERTIES TIMEOUT 300)
endif()
