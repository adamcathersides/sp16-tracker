#!/usr/bin/env bash
# Builds deck for the SP-16 (preset sp16: armel/softfp NEON, glibc 2.13, Release; the minimal example with its app-info
# note) in the toolchain container and checks that it needs no glibc symbol newer than 2.13. The program for the stick:
# deliverables/sp16/minimal.
#
#   scripts/sp16-build.sh [toolchain image] [-jN]      defaults: sp16-toolchain:v2-gcc13, -j4
set -euo pipefail
image=${1:-sp16-toolchain:v2-gcc13}
jobs=${2:--j4}
root=$(cd "$(dirname "$0")/.." && pwd)
docker run --rm -v "$root":/w -w /w -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -e JOBS="$jobs" "$image" sh -ec '
  trap "chown -R \$HOST_UID:\$HOST_GID build/sp16 deliverables 2>/dev/null || true" EXIT
  cmake --preset sp16 >/dev/null
  cmake --build --preset sp16 -- $JOBS
  sh toolchains/sp16/check-glibc.sh build/sp16/examples/minimal
  python3 tools/gen_app_info.py --check build/sp16/examples/minimal'
