#!/bin/sh
# Builds and runs tools/v1-capture/capture.cpp against a configured and built v1 checkout (the v1 oracle; v2 never
# builds this). Usage: tools/v1-capture/build.sh <v1-checkout> <v1-build-dir> <out-dir>
#   e.g. tools/v1-capture/build.sh ~/freesp16-extaudio ~/freesp16-extaudio/build/host-fast /tmp/v1cap
# The compile and link lines are v1's own snapshot-test lines (ninja -t commands), with this file in place of
# SnapshotTest.cpp and without Catch2's main.
set -eu
v1=$(cd "$1" && pwd); build=$(cd "$2" && pwd); out=$3
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
cd "$build"
compile=$(ninja -t commands tests/freesp16_snapshot | grep -m1 "SnapshotTest.cpp")
link=$(ninja -t commands tests/freesp16_snapshot | tail -1)
compile=$(printf '%s' "$compile" | sed "s|/usr/bin/ccache ||; s| -o [^ ]*SnapshotTest.cpp.o| -o $out/capture.o|; s| -c [^ ]*SnapshotTest.cpp| -c $here/capture.cpp|; s|-MD -MT [^ ]* -MF [^ ]*||")
eval "$compile"
link=$(printf '%s' "$link" | sed 's|^: && ||; s| && :$||' | tr ' ' '\n' | grep -v "freesp16_snapshot.dir\|libCatch2Main\|link.d" | tr '\n' ' ')
link=$(printf '%s' "$link" | sed "s|-o tests/freesp16_snapshot|-o $out/capture $out/capture.o|")
eval "$link"
"$out/capture" "$out"
echo "v1 checkout: $(git -C "$v1" rev-parse --short HEAD)"
