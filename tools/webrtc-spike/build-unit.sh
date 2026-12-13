#!/bin/sh
# WebRTC spike (docs/tracker/WEBRTC.md): builds mbedTLS 3.6.8 + libdatachannel v0.24.9 (data channels only) and the
# spike server for the SP-16 in the toolchain container. Sources are fetched into $WORK (default ./webrtc-work).
#   tools/webrtc-spike/build-unit.sh [work dir]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
work=$(mkdir -p "${1:-$root/webrtc-work}" && cd "${1:-$root/webrtc-work}" && pwd)
mkdir -p "$work/src" "$work/spike"
cp "$here"/spike.cpp "$here"/index.html "$here"/ecgen.c "$work/spike/"
[ -d "$work/src/libdatachannel" ] || git clone -q --depth 1 --branch v0.24.9 --recurse-submodules --shallow-submodules \
    https://github.com/paullouisageneau/libdatachannel.git "$work/src/libdatachannel"
if [ ! -d "$work/src/mbedtls" ]; then
  git clone -q --depth 1 --branch v3.6.8 --recurse-submodules --shallow-submodules https://github.com/Mbed-TLS/mbedtls.git "$work/src/mbedtls"
  (cd "$work/src/mbedtls" && python3 scripts/config.py set MBEDTLS_SSL_DTLS_SRTP)   # libdatachannel needs it
  # The unit's kernel (3.0) has no getrandom(): mbedTLS then reads /dev/random, which blocks ~9 s per seed there.
  printf '\n#define MBEDTLS_PLATFORM_DEV_RANDOM "/dev/urandom"\n' >> "$work/src/mbedtls/include/mbedtls/mbedtls_config.h"
fi
docker run --rm -v "$work":/w -v "$root/deck":/deck -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" sp16-toolchain:v2-gcc13 sh -ec '
TC=/deck/toolchains/sp16/sp16-armel.cmake; cd /w; rm -rf build-arm prefix-arm; mkdir -p build-arm
cmake -S src/mbedtls -B build-arm/mbedtls -G Ninja -DCMAKE_TOOLCHAIN_FILE=$TC -DCMAKE_BUILD_TYPE=Release -DENABLE_TESTING=OFF \
  -DENABLE_PROGRAMS=OFF -DUSE_SHARED_MBEDTLS_LIBRARY=OFF -DCMAKE_INSTALL_PREFIX=/w/prefix-arm >/dev/null
ninja -C build-arm/mbedtls -j4 install >/dev/null
cmake -S src/libdatachannel -B build-arm/ldc -G Ninja -DCMAKE_TOOLCHAIN_FILE=$TC -DCMAKE_BUILD_TYPE=Release -DUSE_MBEDTLS=ON \
  -DNO_MEDIA=ON -DNO_EXAMPLES=ON -DNO_TESTS=ON -DMbedTLS_INCLUDE_DIR=/w/prefix-arm/include \
  -DMbedTLS_LIBRARY=/w/prefix-arm/lib/libmbedtls.a -DMbedCrypto_LIBRARY=/w/prefix-arm/lib/libmbedcrypto.a \
  -DMbedX509_LIBRARY=/w/prefix-arm/lib/libmbedx509.a >/dev/null
ninja -C build-arm/ldc -j4 datachannel-static >/dev/null
L=build-arm/ldc; P=prefix-arm/lib; F="-march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=softfp --sysroot=/opt/sp16/sysroot"
arm-linux-gnueabi-g++ -std=c++17 -O2 $F -o spike/spike-arm spike/spike.cpp -Isrc/libdatachannel/include $L/libdatachannel-static.a \
  $L/deps/libjuice/libjuice-static.a $L/deps/usrsctp/usrsctplib/libusrsctp.a $P/libmbedtls.a $P/libmbedx509.a $P/libmbedcrypto.a \
  $P/libeverest.a $P/libp256m.a -static-libstdc++ -static-libgcc -lpthread -lrt \
  -Wl,-rpath-link=/opt/sp16/sysroot/lib/arm-linux-gnueabi:/opt/sp16/sysroot/usr/lib/arm-linux-gnueabi
arm-linux-gnueabi-strip spike/spike-arm
arm-linux-gnueabi-gcc -O2 $F -o spike/ecgen spike/ecgen.c -Iprefix-arm/include $P/libmbedcrypto.a $P/libeverest.a $P/libp256m.a -lrt -lpthread
sh /deck/toolchains/sp16/check-glibc.sh spike/spike-arm
chown -R $HOST_UID:$HOST_GID /w/build-arm /w/prefix-arm /w/spike'
ls -la "$work/spike/spike-arm"
