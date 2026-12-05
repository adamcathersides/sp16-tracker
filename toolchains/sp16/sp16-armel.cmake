# CMake toolchain file for the SP-16 (ARMv7-A Cortex-A9, armel/softfp, glibc 2.13). Selects deck's sp16 platform, so
# `cmake -DCMAKE_TOOLCHAIN_FILE=<deck>/toolchains/sp16/sp16-armel.cmake` is all an app needs (inside the toolchain image).
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER   arm-linux-gnueabi-gcc)
set(CMAKE_CXX_COMPILER arm-linux-gnueabi-g++)
# The archivers with the LTO plug-in: static libraries keep the symbol tables of LTO objects.
set(CMAKE_AR     arm-linux-gnueabi-gcc-ar CACHE FILEPATH "gcc-ar (LTO plug-in)")
set(CMAKE_RANLIB arm-linux-gnueabi-gcc-ranlib CACHE FILEPATH "gcc-ranlib (LTO plug-in)")
set(CMAKE_SYSROOT /opt/sp16/sysroot)
set(CMAKE_FIND_ROOT_PATH /opt/sp16/sysroot)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

set(SP16_ARCH_FLAGS "-march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=softfp")
# Large files: a 32-bit off_t makes stat() fail with EOVERFLOW on files of 2 GiB or more (a stick's long WAVs).
set(SP16_LFS_FLAGS "-D_FILE_OFFSET_BITS=64 -D_LARGEFILE_SOURCE")
set(CMAKE_C_FLAGS_INIT   "${SP16_ARCH_FLAGS} ${SP16_LFS_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${SP16_ARCH_FLAGS} ${SP16_LFS_FLAGS}")
# Dynamic link against the firmware's own glibc (the emulator's hardware shim is an LD_PRELOAD library),
# but carry our own C++ runtime: the firmware's libstdc++ is from GCC 4.6.
# -rpath-link: the sysroot is Debian multiarch (lib/arm-linux-gnueabi); ld does not search it for a library's own
# dependencies (libX11 -> libxcb -> libXau, libdl) unless told to.
# --as-needed: link only what is referenced, so a library the firmware lacks never becomes DT_NEEDED.
set(SP16_RPATH_LINK "-Wl,-rpath-link=/opt/sp16/sysroot/lib/arm-linux-gnueabi:/opt/sp16/sysroot/usr/lib/arm-linux-gnueabi")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static-libstdc++ -static-libgcc -Wl,--as-needed ${SP16_RPATH_LINK}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-static-libstdc++ -static-libgcc -Wl,--as-needed ${SP16_RPATH_LINK}")
# Plug-ins (.clap MODULE libraries) too: the unit's libstdc++ is older than the toolchain's (the SDK's rule).
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-static-libstdc++ -static-libgcc -Wl,--as-needed ${SP16_RPATH_LINK}")

# pkg-config for the target sysroot (a wrapper, so native host tools keep the plain native pkg-config).
set(PKG_CONFIG_EXECUTABLE /usr/local/bin/sp16-pkg-config CACHE FILEPATH "pkg-config for the SP-16 sysroot")

# Link-time optimisation of Release builds (deck's and the app's code inlined across libraries): DECK_LTO=OFF to go
# without. It applies to every target configured with this toolchain.
set(DECK_LTO ON CACHE BOOL "Link-time optimisation for Release builds on the SP-16")
if(DECK_LTO)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

# deck builds its SP-16 platform with this toolchain unless told otherwise (headless tests under qemu, for instance).
set(DECK_PLATFORM sp16 CACHE STRING "Target platform: sp16 | linux | headless (planned: pi5 | macos | windows | android)")
