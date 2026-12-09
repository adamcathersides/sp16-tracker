#!/usr/bin/env bash
# Prints the version the next SP-16 Tracker release gets (.github/workflows/release.yml runs it on every push to
# main). SP16_TRACKER_VERSION in CMakeLists.txt names the series (MAJOR.MINOR) and its first version:
#
#   no tracker-v<MAJOR.MINOR>.* tag yet  → SP16_TRACKER_VERSION itself     (0.1.0)
#   else                                 → the series' newest tag, patch+1 (0.1.0 → 0.1.1 → 0.1.2 …)
#
# To start a new series, raise SP16_TRACKER_VERSION (e.g. 0.2.0) on a branch and merge it. Needs the tags fetched.
#
#   scripts/tracker-next-version.sh            the version
#   scripts/tracker-next-version.sh --previous the newest tracker-v tag before it (any series; empty if none)
set -euo pipefail
cd "$(dirname "$0")/.."

base=$(sed -n 's/^set(SP16_TRACKER_VERSION \([0-9]*\.[0-9]*\.[0-9]*\)).*/\1/p' CMakeLists.txt)
[ -n "$base" ] || { echo "no SP16_TRACKER_VERSION x.y.z in CMakeLists.txt" >&2; exit 1; }
series=${base%.*}

if [ "${1:-}" = --previous ]; then
    git tag -l 'tracker-v*' | sort -V | tail -n 1
    exit 0
fi

latest=$(git tag -l "tracker-v$series.*" | sed 's/^tracker-v//' | grep -E '^[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -n 1 || true)
if [ -z "$latest" ]; then
    echo "$base"
else
    next="$series.$(( ${latest##*.} + 1 ))"
    # A raised patch in CMakeLists.txt (above the newest tag) wins.
    printf '%s\n%s\n' "$next" "$base" | sort -V | tail -n 1
fi
