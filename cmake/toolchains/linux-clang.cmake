# linux, built on linux itself (an old distribution in a vm or container, so the binary asks for an old glibc):
# clang and libc++, the compiler and the library of the macos and web builds, so what the standard leaves to
# the library (sort's order of equals, hash tables' order, number formatting) is the same everywhere.
# clang, clang++ and ld.lld come from the PATH (debian's are in /usr/lib/llvm-N/bin). built on debian 11 with
# clang 19.1.7 and libc++ 19
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_CXX_FLAGS_INIT "-stdlib=libc++")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-stdlib=libc++ -fuse-ld=lld")
