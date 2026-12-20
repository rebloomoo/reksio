# the processor this build is for. macos builds for CMAKE_OSX_ARCHITECTURES (build.sh --arch) while
# CMAKE_SYSTEM_PROCESSOR stays the mac's own, and the dependencies pick their cpu code by it (opus
# its neon, webp and sdl their simd), as the nofma test picks the builds it reads
if(APPLE AND CMAKE_OSX_ARCHITECTURES AND NOT CMAKE_OSX_ARCHITECTURES MATCHES ";")
  set(CMAKE_SYSTEM_PROCESSOR "${CMAKE_OSX_ARCHITECTURES}")
endif()
