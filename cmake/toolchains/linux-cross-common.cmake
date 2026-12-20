# linux from macos: homebrew's clang (llvm) and lld against a debian 11 sysroot (glibc 2.31, libc++ 19 and sdl's
# build headers; tools/linux-sysroot.py makes one), so the binary asks for no newer glibc than the build on
# debian 11 did. linux-cross-x86_64.cmake and linux-cross-aarch64.cmake set
# BLOOMOO_LINUX_ARCH and include this.
#   BLOOMOO_LINUX_SYSROOT (cache or environment): the sysroot of that architecture
#   LLVM_BIN (environment): the folder of clang and clang++ when homebrew's llvm is not where brew puts it
# ld.lld is taken from the PATH or homebrew (formula lld). nothing of the host's headers or libraries gets in
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR ${BLOOMOO_LINUX_ARCH})
set(_triple ${BLOOMOO_LINUX_ARCH}-linux-gnu)

if(NOT DEFINED BLOOMOO_LINUX_SYSROOT AND DEFINED ENV{BLOOMOO_LINUX_SYSROOT})
  set(BLOOMOO_LINUX_SYSROOT "$ENV{BLOOMOO_LINUX_SYSROOT}")
endif()
if(NOT BLOOMOO_LINUX_SYSROOT OR NOT EXISTS "${BLOOMOO_LINUX_SYSROOT}/usr/include/c++/v1")
  message(FATAL_ERROR "BLOOMOO_LINUX_SYSROOT: a debian 11 ${BLOOMOO_LINUX_ARCH} sysroot with libc++ 19, not '${BLOOMOO_LINUX_SYSROOT}'")
endif()
set(BLOOMOO_LINUX_SYSROOT "${BLOOMOO_LINUX_SYSROOT}" CACHE PATH "the debian 11 sysroot of the linux cross-build")
# the try_compile projects get them too
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES BLOOMOO_LINUX_SYSROOT)

# apple's clang has no lld and makes no linux binary: llvm's own
find_program(CMAKE_C_COMPILER NAMES clang HINTS ENV LLVM_BIN PATHS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin NO_DEFAULT_PATH REQUIRED)
find_program(CMAKE_CXX_COMPILER NAMES clang++ HINTS ENV LLVM_BIN PATHS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin NO_DEFAULT_PATH REQUIRED)
find_program(BLOOMOO_LLD NAMES ld.lld HINTS ENV LLVM_BIN PATHS /opt/homebrew/opt/lld/bin /opt/homebrew/bin /usr/local/bin REQUIRED)
get_filename_component(_lld_dir "${BLOOMOO_LLD}" DIRECTORY)
set(CMAKE_C_COMPILER_TARGET ${_triple})
set(CMAKE_CXX_COMPILER_TARGET ${_triple})
set(CMAKE_SYSROOT "${BLOOMOO_LINUX_SYSROOT}")

# no fused multiply-add on any target (CMakeLists.txt says it for our code; here it reaches every dependency too).
# the sysroot's libc++ 19 headers, not homebrew's newer ones beside its clang (their abi and vendor markup differ)
# the source folder's path left out of what __FILE__ puts into the binary (opus's asserts): no path of this mac in it
get_filename_component(_src "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(CMAKE_C_FLAGS_INIT "-ffp-contract=off -ffile-prefix-map=${_src}=.")
set(CMAKE_CXX_FLAGS_INIT "-ffp-contract=off -ffile-prefix-map=${_src}=. -stdlib=libc++ -stdlib++-isystem ${BLOOMOO_LINUX_SYSROOT}/usr/include/c++/v1")
# lld from its own folder (-B), libc++ and libc++abi static (cmake/platform.cmake adds -static-libstdc++), gcc 10's
# crt files and libgcc from the sysroot
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld -B${_lld_dir} -stdlib=libc++")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld -B${_lld_dir} -stdlib=libc++")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-fuse-ld=lld -B${_lld_dir} -stdlib=libc++")

# headers, libraries and pkg-config files from the sysroot only; programs (cmake, python, pkg-config) from the host
set(CMAKE_FIND_ROOT_PATH "${BLOOMOO_LINUX_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${BLOOMOO_LINUX_SYSROOT}")
set(ENV{PKG_CONFIG_LIBDIR} "${BLOOMOO_LINUX_SYSROOT}/usr/lib/${_triple}/pkgconfig:${BLOOMOO_LINUX_SYSROOT}/usr/share/pkgconfig:${BLOOMOO_LINUX_SYSROOT}/usr/lib/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")
