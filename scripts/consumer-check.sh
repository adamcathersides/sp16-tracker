#!/usr/bin/env bash
# Builds examples/minimal the two ways an app consumes deck (tests/consumer): FetchContent from this checkout, and
# find_package() of deck installed from a fresh build. Each program then runs for half a second on the platform.
# Catches a broken export set or package file before an app does.
#
#   scripts/consumer-check.sh [platform]      default: headless (linux and pi5 need their system libraries)
set -euo pipefail
platform=${1:-headless}
root=$(cd "$(dirname "$0")/.." && pwd)
work="$root/build/consumer-$platform"
rm -rf "$work"
mkdir -p "$work"
jobs=-j$(nproc)

echo "== deck → install ($platform)"
cmake -S "$root" -B "$work/deck" -G Ninja -DCMAKE_BUILD_TYPE=Release -DDECK_PLATFORM="$platform" \
      -DDECK_BUILD_TESTS=OFF -DDECK_BUILD_EXAMPLES=OFF -DDECK_INSTALL=ON >/dev/null
cmake --build "$work/deck" -- $jobs >/dev/null
cmake --install "$work/deck" --prefix "$work/prefix" >/dev/null

run() { # <build dir> <how>
    local program="$1/consumer"
    "$program" --seconds=0.5 audio_device=null display=none | tail -n 1 | grep -q "frames, played" ||
        { echo "consumer ($2): the program did not run" >&2; exit 1; }
    echo "ok: $2"
}

echo "== consumer through FetchContent"
cmake -S "$root/tests/consumer" -B "$work/fetch" -G Ninja -DCMAKE_BUILD_TYPE=Release -DDECK_CONSUME=fetch \
      -DFETCHCONTENT_SOURCE_DIR_DECK="$root" -DDECK_PLATFORM="$platform" >/dev/null
cmake --build "$work/fetch" -- $jobs >/dev/null
run "$work/fetch" fetch

echo "== consumer through find_package"
cmake -S "$root/tests/consumer" -B "$work/package" -G Ninja -DCMAKE_BUILD_TYPE=Release -DDECK_CONSUME=package \
      -DCMAKE_PREFIX_PATH="$work/prefix" >/dev/null
cmake --build "$work/package" -- $jobs >/dev/null
run "$work/package" package
