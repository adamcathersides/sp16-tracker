#!/usr/bin/env python3
"""Check the layer rules of plan §3.2 on every `#include "..."` under src/.

  tools/lint/check-deps.py            exit 1 and list every forbidden edge

A file's module is the longest matching prefix in MODULES (src/platform/shared/linux before src/platform/shared before
src/platform/<p>). It may include headers of the modules listed for it, and its own module. Includes of modules that do
not exist yet are still checked, so the table holds from the first line of each new module.

base/, hal/ and platform/ become the deck library (Phase 0 of the deck split): they also stay app-neutral. The app's
name may appear in them only as often as APP_NAME_ALLOW records per file. The table only shrinks: a new mention, or a
file whose count dropped without the table following, fails, so every Phase 0 change lowers it until it is empty.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "src"

L0_4 = ["base", "core", "hal", "dsp", "presets", "model", "params", "fx", "engine", "edit", "audio", "midi", "sync", "plugin", "services"]

# module → modules it may include (besides itself). "base/os" is the OS boundary inside base.
RULES = {
    "base/os": ["base/os", "base/Compiler.h", "base/Config.h", "base/Result.h"],
    "base": ["base"],
    "core": ["base"],  # the instrument's dimensions and index types: app-side, never in the deck layers
    "hal": ["base"],
    "dsp": ["base", "core"],
    "presets": ["base", "core"],
    "model": ["base", "core"],
    "params": ["base", "core", "model"],
    "fx": ["base", "core", "dsp", "params"],
    "engine": ["base", "core", "dsp", "fx", "model", "params"],
    "edit": ["base", "core", "model", "params"],
    "audio": ["base", "core", "hal", "dsp", "engine"],
    "midi": ["base", "core", "hal", "engine"],
    "sync": ["base", "core", "hal", "engine"],
    "plugin": ["base", "core", "hal", "engine", "presets"],
    "services": ["base", "core", "hal", "model", "params", "edit", "dsp"],
    "domain": L0_4,
    "surface": ["base", "core", "hal", "domain"],
    "viewmodel": ["base", "core", "model", "params", "domain"],
    "gui": ["base", "core", "viewmodel", "params", "hal"],
    "app": L0_4 + ["domain", "surface", "viewmodel", "gui", "platform"],
    "platform/shared/linux": ["base", "hal", "platform/shared"],
    "platform/shared": ["base", "hal"],
    "platform/*": ["base", "hal", "platform/shared"],  # platform/<p>: also its own folder
}

INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"')

# The layers that move to the deck library, and the app names they may not carry.
NEUTRAL = ("base", "hal", "platform")
APP_NAME = re.compile(r"freesp16", re.IGNORECASE)

# Mentions left in the deck layers, per file (relative to src/). Phase 0 empties this table.
APP_NAME_ALLOW = {
    "hal/Platform.h": 1,
    "hal/System.h": 1,
    "platform/headless/HeadlessPlatform.cpp": 1,
    "platform/headless/HeadlessPlatform.h": 1,
    "platform/imx6/io/TouchCalibrationFile.cpp": 1,
    "platform/imx6/io/TouchCalibrationFile.h": 1,
    "platform/imx6/system/Imx6Storage.cpp": 3,
    "platform/imx6/system/Imx6Storage.h": 2,
    "platform/linux/LinuxPlatform.cpp": 2,
    "platform/linux/audio/JackAudioDevice.h": 3,
    "platform/linux/audio/JackMidi.cpp": 1,
    "platform/linux/audio/LinuxAudioSystem.cpp": 2,
    "platform/linux/audio/LinuxAudioSystem.h": 1,
    "platform/linux/display/WaylandWindow.cpp": 1,
    "platform/linux/display/WaylandWindow.h": 2,
    "platform/linux/midi/LinuxMidiSystem.h": 1,
    "platform/linux/system/DesktopPower.cpp": 1,
    "platform/linux/system/DesktopPower.h": 1,
    "platform/shared/linux/midi/SeqMidi.cpp": 3,
    "platform/shared/linux/midi/SeqMidi.h": 3,
    "platform/shared/system/BasicStorage.cpp": 5,
    "platform/shared/system/BasicStorage.h": 1,
}


def module_of(rel: str) -> str:
    """Module key for a path relative to src/."""
    parts = rel.split("/")
    if parts[0] == "base" and len(parts) > 1 and parts[1] == "os":
        return "base/os"
    if parts[0] == "platform":
        if len(parts) > 2 and parts[1] == "shared":
            return "platform/shared/linux" if parts[2] == "linux" else "platform/shared"
        return "platform/" + parts[1]
    return parts[0]


def allowed(src_module: str, target: str) -> bool:
    # platform/shared is OS-neutral: it never includes its OS sub-folders.
    if src_module == "platform/shared" and target.startswith("platform/shared/linux"):
        return False
    if target == src_module or target.startswith(src_module + "/"):
        return True
    key = "platform/*" if src_module.startswith("platform/") and not src_module.startswith("platform/shared") \
        else src_module
    return any(target == r or target.startswith(r + "/") for r in RULES.get(key, []))


def main() -> int:
    errors = []
    for path in sorted(SRC.rglob("*")):
        if path.suffix not in (".h", ".cpp", ".inc", ".def") or not path.is_file():
            continue
        rel = path.relative_to(SRC).as_posix()
        mod = module_of(rel)
        text = path.read_text(errors="replace")
        if rel.split("/")[0] in NEUTRAL:
            found, allow = len(APP_NAME.findall(text)), APP_NAME_ALLOW.get(rel, 0)
            if found > allow:
                errors.append(f"src/{rel}: names the app {found} time(s), {allow} allowed (deck layers stay app-neutral)")
            elif found < allow:
                errors.append(f"src/{rel}: names the app {found} time(s): lower APP_NAME_ALLOW to {found}")
        for n, line in enumerate(text.splitlines(), 1):
            m = INCLUDE.match(line)
            if not m:
                continue
            inc = m.group(1)
            if "/" not in inc:  # a sibling header without a path (generated .inc next to the file)
                continue
            if not allowed(mod, inc):
                errors.append(f"src/{rel}:{n}: {mod} may not include {inc}")
    for rel in APP_NAME_ALLOW:
        if not (SRC / rel).is_file():
            errors.append(f"src/{rel}: gone: drop it from APP_NAME_ALLOW")
    for e in errors:
        print(e)
    if errors:
        print(f"check-deps: {len(errors)} forbidden include(s)", file=sys.stderr)
        return 1
    print("check-deps: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
