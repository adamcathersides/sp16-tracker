# CMake toolchain file for the Raspberry Pi 5 (BCM2712, Cortex-A76, aarch64, Raspberry Pi OS bookworm 64-bit) from an
# x86-64 Debian/Ubuntu host: the distribution's cross compiler (apt install g++-aarch64-linux-gnu) and a sysroot copied
# from the Pi (rsync -a pi:/{lib,usr/include,usr/lib} $PI5_SYSROOT/, with libasound2-dev, libdrm-dev, libx11-dev,
# libxext-dev and libxi-dev installed on the Pi first). Selects deck's pi5 platform. Building on the Pi itself needs no
# toolchain file: `cmake -DDECK_PLATFORM=pi5`.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)

if(NOT PI5_SYSROOT)
    set(PI5_SYSROOT "$ENV{PI5_SYSROOT}")
endif()
if(NOT PI5_SYSROOT)
    set(PI5_SYSROOT /opt/pi5/sysroot)
endif()
set(CMAKE_SYSROOT ${PI5_SYSROOT})
set(CMAKE_FIND_ROOT_PATH ${PI5_SYSROOT})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

set(CMAKE_C_FLAGS_INIT "-mcpu=cortex-a76")
set(CMAKE_CXX_FLAGS_INIT "-mcpu=cortex-a76")
set(PI5_RPATH_LINK "-Wl,-rpath-link=${PI5_SYSROOT}/lib/aarch64-linux-gnu:${PI5_SYSROOT}/usr/lib/aarch64-linux-gnu")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-Wl,--as-needed ${PI5_RPATH_LINK}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-Wl,--as-needed ${PI5_RPATH_LINK}")

# pkg-config of the sysroot, not the host's.
set(ENV{PKG_CONFIG_DIR} "")
set(ENV{PKG_CONFIG_LIBDIR} "${PI5_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:${PI5_SYSROOT}/usr/share/pkgconfig")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${PI5_SYSROOT}")

set(DECK_PLATFORM pi5 CACHE STRING "Target platform: sp16 | linux | headless | pi5 (planned: macos, windows, android)")
