# linux arm64 (aarch64) from macos: cmake --preset linux-cross-arm64 (linux-cross-common.cmake has the rest)
set(BLOOMOO_LINUX_ARCH aarch64)
include("${CMAKE_CURRENT_LIST_DIR}/linux-cross-common.cmake")
