#!/usr/bin/env bash
# Builds tools/sp16-probe/probe.c for the SP-16 (armel, softfp, glibc 2.13) in the toolchain container and checks it.
# Output: deliverables/unit-armel/sp16-probe (copy it to the stick's root next to autoexec.bin).
#
#   tools/sp16-probe/build.sh [toolchain image]      default: sp16-toolchain:v2-gcc13
set -euo pipefail
image=${1:-sp16-toolchain:v2-gcc13}
root=$(cd "$(dirname "$0")/../.." && pwd)
deck=$(cd "${DECK_DIR:-$root/../deck}" && pwd)
mkdir -p "$root/deliverables/unit-armel"
docker run --rm -v "$root":/w -v "$deck":/deck -w /w -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" "$image" sh -ec '
  out=deliverables/unit-armel/sp16-probe
  trap "chown \$HOST_UID:\$HOST_GID \$out 2>/dev/null || true" EXIT
  arm-linux-gnueabi-gcc --sysroot=/opt/sp16/sysroot -march=armv7-a -mtune=cortex-a9 -mfloat-abi=softfp \
    -std=gnu99 -O2 -Wall -Wextra -Werror -o "$out" tools/sp16-probe/probe.c -lrt \
    -Wl,-rpath-link=/opt/sp16/sysroot/lib/arm-linux-gnueabi:/opt/sp16/sysroot/usr/lib/arm-linux-gnueabi
  arm-linux-gnueabi-strip "$out"
  sh /deck/toolchains/sp16/check-glibc.sh "$out"
  arm-linux-gnueabi-readelf -n "$out" | grep APPINFO'
ls -l "$root/deliverables/unit-armel/sp16-probe"
