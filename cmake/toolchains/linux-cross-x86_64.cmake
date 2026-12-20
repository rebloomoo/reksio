# linux x86_64 from macos: cmake --preset linux-cross-x86_64 (linux-cross-common.cmake has the rest)
set(BLOOMOO_LINUX_ARCH x86_64)
include("${CMAKE_CURRENT_LIST_DIR}/linux-cross-common.cmake")
