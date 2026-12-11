#!/usr/bin/env bash
# Packages an SP-16 Tracker unit build for a GitHub release (.github/workflows/release.yml runs it on a
# push to main, after scripts/unit-build.sh):
#
#   dist/sp16-tracker                          the stripped device binary (deliverables/unit-armel/sp16-tracker)
#   dist/sp16-tracker-<version>-armel.tar.gz   the same binary with LICENSE, THIRD_PARTY.md and INSTALL.txt
#   dist/sp16-tracker-linux-x86_64             the Linux desktop app on its own (deliverables/linux-release/sp16-tracker)
#   dist/sp16-tracker-<version>-linux-x86_64.tar.gz
#                                              the Linux desktop app (deliverables/linux-release/sp16-tracker, when it
#                                              is there) with LICENSE, THIRD_PARTY.md and INSTALL.txt
#   dist/sp16-tracker-<version>.sha256         SHA-256 sums of the files above
#   deliverables/release-notes.md              the notes (below), then install notes and the files table
#
# The notes: CHANGELOG-TRACKER.md's `## [<version>]` section when it has one, else the commits since <previous-tag>
# (every commit when there is none).
#
#   scripts/tracker-release-package.sh <version> [<previous-tag>]
set -euo pipefail
version=${1:?usage: scripts/tracker-release-package.sh <version>}
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

previous=${2:-}
binary=deliverables/unit-armel/sp16-tracker
[ -f "$binary" ] || { echo "$binary is missing: run scripts/unit-build.sh first" >&2; exit 1; }
file "$binary" | grep -q "ELF 32-bit LSB executable, ARM" || { echo "$binary is not an ARM executable" >&2; exit 1; }

name=sp16-tracker
pkg=$name-$version-armel
rm -rf dist && mkdir -p dist deliverables
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir "$stage/$pkg"
install -m 755 "$binary" "dist/$name"
install -m 755 "$binary" "$stage/$pkg/$name"
install -m 644 LICENSE THIRD_PARTY.md "$stage/$pkg/"
cat > "$stage/$pkg/INSTALL.txt" <<EOF
SP-16 Tracker $version for the Pioneer DJ TORAIZ SP-16 (armel, glibc 2.13). Experimental.

Copy $name to the root of a FAT32 USB stick, next to the boot menu's autoexec.bin
(https://github.com/freesp16/bootmenu, 1.3.0 or later). Switch the SP-16 on without the stick, wait for its own
software, plug the stick in and choose $name in the boot menu. Nothing is written to the instrument's firmware; the
app's projects, samples and settings go to $name-data/ on the stick ($name.conf for settings). The file may be
renamed: its name, without .bin, .elf, .app or .enc, names that folder and file.

Projects are not compatible with freesp16 or the stock software. Keep backups.
Manual: https://adamcathersides.github.io/sp16-tracker/
Source: https://github.com/adamcathersides/sp16-tracker (the v$version tag)
Licence: AGPL-3.0-only (LICENSE). Third-party components: THIRD_PARTY.md.
Not affiliated with or endorsed by Pioneer DJ, AlphaTheta or the freesp16 project.
EOF
chmod 644 "$stage/$pkg/INSTALL.txt"
tar -C "$stage" --owner=0 --group=0 --numeric-owner -czf "dist/$pkg.tar.gz" "$pkg"

desktop=deliverables/linux-release/sp16-tracker
dpkg=$name-$version-linux-x86_64
has_desktop=0
if [ -f "$desktop" ]; then
    file "$desktop" | grep -q "ELF 64-bit LSB .*x86-64" || { echo "$desktop is not an x86-64 executable" >&2; exit 1; }
    has_desktop=1
    mkdir "$stage/$dpkg"
    install -m 755 "$desktop" "dist/$name-linux-x86_64"
    install -m 755 "$desktop" "$stage/$dpkg/$name"
    install -m 644 LICENSE THIRD_PARTY.md "$stage/$dpkg/"
    cat > "$stage/$dpkg/INSTALL.txt" <<EOF
SP-16 Tracker $version, the Linux desktop app (x86-64). Experimental.

Built on Ubuntu 24.04: it runs there and on Linux systems of the same age or newer, with ALSA and the X11 (Xext, Xi)
and EGL / GLES libraries installed (Ubuntu: libasound2t64 libx11-6 libxext6 libxi6 libegl1 libgles2). Older systems:
build it from source (README.md). Run ./$name; settings go to ~/.config/freesp16, projects and samples to
~/.local/share/freesp16. Keys, mouse and settings: https://adamcathersides.github.io/sp16-tracker/manual/desktop.html

Projects are not compatible with freesp16 or the stock software. Keep backups.
Source: https://github.com/adamcathersides/sp16-tracker (the v$version tag)
Licence: AGPL-3.0-only (LICENSE). Third-party components: THIRD_PARTY.md.
Not affiliated with or endorsed by Pioneer DJ, AlphaTheta or the freesp16 project.
EOF
    chmod 644 "$stage/$dpkg/INSTALL.txt"
    tar -C "$stage" --owner=0 --group=0 --numeric-owner -czf "dist/$dpkg.tar.gz" "$dpkg"
fi

(cd dist && sha256sum "$name" "$pkg.tar.gz" $([ $has_desktop = 1 ] && echo "$name-linux-x86_64 $dpkg.tar.gz") > "$name-$version.sha256")

if [ -n "$previous" ]; then range="$previous..HEAD"; else range=HEAD; fi
git log --no-merges --format='- %s (%h)' "$range" > "$stage/commits.md"

python3 - "$version" "$stage/commits.md" "$previous" "$has_desktop" > deliverables/release-notes.md <<'EOF'
import re, sys
version, commits, previous = sys.argv[1], open(sys.argv[2], encoding="utf-8").read().strip(), sys.argv[3]
desktop = sys.argv[4] == "1"
text = open("CHANGELOG-TRACKER.md", encoding="utf-8").read()
sections = re.findall(r"^## \[([^\]]+)\]([^\n]*)\n(.*?)(?=^## \[|\Z)", text, re.S | re.M)
found = {v: (date, body) for v, date, body in sections}
if version in found and found[version][1].strip():
    body = re.sub(r"^### ", "## ", found[version][1].strip(), flags=re.M)
else:
    since = f" since {previous}" if previous else ""
    body = f"## Changes{since}\n{commits or '- (no code changes)'}"
desktop_install = f"""

**Linux desktop** (x86-64, built on Ubuntu 24.04; runs there and on newer systems with ALSA, X11 and EGL / GLES):
download `sp16-tracker-linux-x86_64`, make it executable (`chmod +x sp16-tracker-linux-x86_64`) and run it, or
unpack `sp16-tracker-{version}-linux-x86_64.tar.gz` (with the licences and install notes). See the manual's
[desktop chapter](https://adamcathersides.github.io/sp16-tracker/manual/desktop.html).""" if desktop else ""
desktop_row = f"""
| `sp16-tracker-linux-x86_64` | the Linux desktop app (x86-64) |
| `sp16-tracker-{version}-linux-x86_64.tar.gz` | the Linux desktop app (x86-64) with LICENSE, THIRD_PARTY.md and INSTALL.txt |""" if desktop else ""
desktop_built = ", the desktop app with the `linux-release` preset on Ubuntu 24.04" if desktop else ""
print(f"""{body}

## Install
**SP-16**: copy `sp16-tracker` to the root of a FAT32 USB stick next to the [boot menu](https://github.com/freesp16/bootmenu)'s
`autoexec.bin` (1.3.0 or later), plug it into the running SP-16 and choose it in the menu. To update, copy the new
file over the old one; `sp16-tracker-data/` stays. See the [manual](https://adamcathersides.github.io/sp16-tracker/).{desktop_install}

## Files
| File | What it is |
|---|---|
| `sp16-tracker` | the SP-16 binary (armel, glibc 2.13): this one goes on the USB stick |
| `sp16-tracker-{version}-armel.tar.gz` | the same binary with LICENSE, THIRD_PARTY.md and INSTALL.txt |{desktop_row}
| `sp16-tracker-{version}.sha256` | SHA-256 sums of the files above |

Built by GitHub Actions from `main` (tag `v{version}`) after the CI checks passed (the SP-16 binary in deck's
toolchains/sp16 container with `scripts/unit-build.sh`, glibc symbols checked ≤ 2.13{desktop_built}).""")
EOF
ls -l dist
