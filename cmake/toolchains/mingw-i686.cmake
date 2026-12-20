# windows 7 and later, 32 bit: cmake --preset windows-i686
set(BLOOMOO_MINGW_ARCH i686)
include("${CMAKE_CURRENT_LIST_DIR}/mingw-common.cmake")
# doubles in sse registers, as on x86_64, arm64 and wasm: the x87's 80 bit temporaries would round differently
# (the ports emulate the dlls' x87 themselves). 2 gb is not enough headroom next to the packed data: 4 gb
set(CMAKE_C_FLAGS_INIT "-msse2 -mfpmath=sse")
set(CMAKE_CXX_FLAGS_INIT "-msse2 -mfpmath=sse")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-Wl,--large-address-aware")
