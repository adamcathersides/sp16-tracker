#!/usr/bin/env bash
# Cuts an SP-16 Tracker release: on an up-to-date, clean `main`, sets SP16_TRACKER_VERSION in CMakeLists.txt, dates
# the version's CHANGELOG-TRACKER.md section, commits "release: SP-16 Tracker <version>", makes the annotated tag
# tracker-v<version> and, after asking, pushes main and the tag. The tag starts .github/workflows/release.yml, which
# runs CI and then builds and publishes the release.
#
#   scripts/tracker-release.sh <version>          e.g. scripts/tracker-release.sh 0.1.0
set -euo pipefail
version=${1:?usage: scripts/tracker-release.sh <version>}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "version must be x.y.z, not $version" >&2; exit 1; }
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
tag=tracker-v$version

[ "$(git rev-parse --abbrev-ref HEAD)" = main ] || { echo "check out main first" >&2; exit 1; }
[ -z "$(git status --porcelain)" ] || { echo "the working tree is not clean" >&2; exit 1; }
git fetch -q origin main --tags
[ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] || { echo "main is not origin/main: pull or push first" >&2; exit 1; }
! git rev-parse -q --verify "refs/tags/$tag" >/dev/null || { echo "$tag exists already" >&2; exit 1; }
grep -q "^## \[$version\]" CHANGELOG-TRACKER.md || { echo "CHANGELOG-TRACKER.md has no [$version] section" >&2; exit 1; }

today=$(date -u +%Y-%m-%d)
sed -i "s/^set(SP16_TRACKER_VERSION [0-9][0-9.]*)/set(SP16_TRACKER_VERSION $version)/" CMakeLists.txt
sed -i "s/^## \[$version\] - Unreleased/## [$version] - $today/" CHANGELOG-TRACKER.md
grep -q "^set(SP16_TRACKER_VERSION $version)" CMakeLists.txt || { echo "could not set the version in CMakeLists.txt" >&2; exit 1; }
if ! git diff --quiet; then
    git commit -q -am "release: SP-16 Tracker $version"
fi
git tag -a "$tag" -m "SP-16 Tracker $version"
echo "Tagged $tag at $(git rev-parse --short HEAD)."
read -r -p "Push main and $tag to origin (starts the release build)? [y/N] " answer
if [ "$answer" = y ] || [ "$answer" = Y ]; then
    git push origin main "$tag"
    # Development continues on tracker-first: bring it up to the release commit (fast-forward only).
    if git merge-base --is-ancestor origin/tracker-first HEAD; then
        git push origin HEAD:tracker-first
        git branch -f tracker-first HEAD 2>/dev/null || true
    else
        echo "tracker-first has commits main lacks: merge main into it yourself"
    fi
    echo "Pushed. Watch it: gh run list --workflow release.yml"
else
    echo "Not pushed. Later: git push origin main $tag   (or undo: git tag -d $tag; git reset --hard origin/main)"
fi
