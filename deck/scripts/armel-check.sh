#!/usr/bin/env bash
# deck's tests on the unit's ABI: the armel-headless preset (headless platform, armel/softfp NEON, glibc 2.13) built in
# the toolchain container, the glibc check on every test program, then every test program under qemu-arm.
#
#   scripts/armel-check.sh [toolchain image]          default: sp16-toolchain:v2-gcc13
set -euo pipefail
image=${1:-sp16-toolchain:v2-gcc13}
root=$(cd "$(dirname "$0")/.." && pwd)
docker run --rm -v "$root":/w -w /w -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" "$image" sh -ec '
  trap "chown -R \$HOST_UID:\$HOST_GID build/armel-headless" EXIT
  cmake --preset armel-headless >/dev/null
  cmake --build --preset armel-headless
  sh toolchains/sp16/check-glibc.sh build/armel-headless/tests/tests_*[!.cmake]
  status=0
  ulimit -c 0
  export DECK_QEMU=$(command -v qemu-arm) DECK_QEMU_SYSROOT=/opt/sp16/sysroot
  for t in build/armel-headless/tests/tests_*; do
    case "$t" in *.cmake) continue;; esac
    printf "%-48s " "$t"
    qemu-arm -L /opt/sp16/sysroot "$t" >/tmp/out.txt 2>&1 && grep -E "^(All tests passed|test cases:)" /tmp/out.txt || { status=1; cat /tmp/out.txt; }
  done
  exit $status'
