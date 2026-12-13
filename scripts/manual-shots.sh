#!/bin/sh
# Renders the user manual's screenshots (tests/snapshot/test_manual.cpp) into site/src/assets/shots as PNG,
# then redraws the annotated pictures that use them (tools/manual/).
# Needs the linux-gcc build (ninja) and ImageMagick's `convert`.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build=${BUILD:-$root/build/linux-gcc}
out=$root/site/src/assets/shots
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
ninja -C "$build" -j2 tests/tests_snapshot
(cd "$root" && MANUAL_SHOTS=$tmp ASAN_OPTIONS=detect_leaks=0 "$build/tests/tests_snapshot" "[.manual]")
mkdir -p "$out"
for f in "$tmp"/*.ppm; do
    convert "$f" -strip "$out/$(basename "${f%.ppm}").png"
done
echo "wrote $(ls "$out"/*.png | wc -l) screenshots to $out"
python3 "$root/tools/manual/panel-diagram.py"
python3 "$root/tools/manual/screen-diagram.py"
