#!/usr/bin/env bash
# Packages a unit build for a GitHub release (.github/workflows/release.yml runs it on a v<version> tag):
#
#   dist/freesp16                         the stripped device binary (deliverables/unit-armel/sp16-tracker)
#   dist/freesp16-<version>-armel.tar.gz  the same binary with LICENSE, LICENSING.md, THIRD_PARTY.md and INSTALL.txt
#   dist/freesp16-<version>.sha256        SHA-256 sums of the two files above
#   deliverables/release-notes.md         the CHANGELOG.md section of <version>, then the files table; with <since>,
#                                         every section after <since> up to <version>, each under its version
#
# The version must be the one project() in CMakeLists.txt names and must have a section in CHANGELOG.md.
#
#   scripts/release-package.sh <version> [<since>]          after scripts/unit-build.sh
set -euo pipefail
version=${1:?usage: scripts/release-package.sh <version> [<since>]}
since=${2:-}
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

project=$(sed -n 's/^project(freesp16 VERSION \([0-9.]*\) .*/\1/p' CMakeLists.txt)
[ "$project" = "$version" ] || { echo "CMakeLists.txt says $project, not $version" >&2; exit 1; }
binary=deliverables/unit-armel/sp16-tracker
[ -f "$binary" ] || { echo "$binary is missing: run scripts/unit-build.sh first" >&2; exit 1; }
file "$binary" | grep -q "ELF 32-bit LSB executable, ARM" || { echo "$binary is not an ARM executable" >&2; exit 1; }

rm -rf dist && mkdir -p dist
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
pkg=freesp16-$version-armel
mkdir "$stage/$pkg"
install -m 755 "$binary" dist/freesp16
install -m 755 "$binary" "$stage/$pkg/freesp16"
install -m 644 LICENSE LICENSING.md THIRD_PARTY.md "$stage/$pkg/"
cat > "$stage/$pkg/INSTALL.txt" <<EOF
Free Sixteen $version for the SP-16 (armel, glibc 2.13).
Copy freesp16 to the root of a FAT32 USB stick, next to the boot menu's autoexec.bin (the bootmenu project
of the same GitHub organisation, version 1.3.0 or later: the POWER key and AUTO STANDBY need it). The file may be
renamed: its name, without .bin, .elf, .app or .enc, names its data folder and settings file. Plug the stick into the
instrument once its own software is running and choose freesp16 in the boot menu. Nothing is written to the
instrument's firmware; the app's data goes to freesp16-data/ on the stick.
Settings: key=value lines in freesp16.conf on the stick (passed as FREESP16_<KEY> variables).
Licence: AGPL-3.0-only, or a commercial licence (see LICENSING.md).
Plug-ins: CLAP plug-ins built for the unit go in Plugins/ at the root of the stick (the sp16plugins standard).
EOF
chmod 644 "$stage/$pkg/INSTALL.txt"
tar -C "$stage" --owner=0 --group=0 --numeric-owner -czf "dist/$pkg.tar.gz" "$pkg"
(cd dist && sha256sum freesp16 "$pkg.tar.gz" > "freesp16-$version.sha256")

# Release notes: the version's CHANGELOG.md section, one heading level up, then how to update and the files. With
# <since>: every section from <version> down to the one after <since>, each under a "## <version> - <date>" heading.
python3 - "$version" "$since" > deliverables/release-notes.md <<'EOF'
import re, sys
version, since = sys.argv[1], sys.argv[2]
text = open("CHANGELOG.md", encoding="utf-8").read()
sections = re.findall(r"^## \[([^\]]+)\]([^\n]*)\n(.*?)(?=^## \[|\Z)", text, re.S | re.M)
names = [v for v, _, _ in sections]
if version not in names or not sections[names.index(version)][2].strip():
    sys.exit(f"CHANGELOG.md has no section for {version}")
if not since:
    body = re.sub(r"^### ", "## ", sections[names.index(version)][2].strip(), flags=re.M)
else:
    if since not in names or names.index(since) <= names.index(version):
        sys.exit(f"CHANGELOG.md has no section for {since} older than {version}")
    parts = [f"Every change since {since}, newest first."]
    for v, date, part in sections[names.index(version):names.index(since)]:
        parts.append(f"## {v}{date}\n\n{part.strip()}")
    body = "\n\n".join(parts)
print(f"""{body}

To update, copy the new `freesp16` over the old one. `freesp16-data/` stays.

The changes of every version since 0.1.0 are in [CHANGELOG.md](https://github.com/freesp16/freesp16/blob/v{version}/CHANGELOG.md).

## Files
| File | What it is |
|---|---|
| `freesp16` | the device binary (armel, glibc 2.13). Copy it to the root of a FAT32 USB stick, next to the boot menu's `autoexec.bin` (1.3.0 or later). |
| `freesp16-{version}-armel.tar.gz` | the same binary with LICENSE, LICENSING.md, THIRD_PARTY.md and INSTALL.txt |
| `freesp16-{version}.sha256` | SHA-256 sums of the two files above |

Built by GitHub Actions from the `v{version}` tag (deck's toolchains/sp16/Dockerfile, `scripts/unit-build.sh`, glibc symbols checked ≤ 2.13).""")
EOF
ls -l dist
