#!/usr/bin/env python3
"""Check the layer rules of plan §3.2 on every `#include "..."` under src/.

  tools/lint/check-deps.py            exit 1 and list every forbidden edge

A file's module is its first folder under src/. It may include headers of the modules listed for it, and its own
module. deck's headers count as the layers they were in freesp16: "deck/base/…", "deck/os/…" and "deck/Config.h" as
base, "deck/hal/…" as hal, "deck/boards/…" as boards, "deck/platforms/…" (a backend's own headers) as platform,
"deck/render/…" as gui/render (the GUI's drawing), "deck/midi/…" as midi, "deck/bootmenu/…" and "deck/runtime/…"
as app (only the program talks to its launcher and runs the frames). Includes of modules that do not exist yet are
still checked, so the table holds from the first line of each new module.

"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "src"

L0_4 = ["base", "core", "hal", "dsp", "presets", "model", "params", "fx", "engine", "edit", "audio", "midi", "sync", "plugin", "services"]

# module → modules it may include (besides itself). base, hal, boards and platform are deck's (deck_layer below).
RULES = {
    "core": ["base"],  # the instrument's dimensions and index types: app-side, never in the deck layers
    "dsp": ["base", "core"],
    "presets": ["base", "core"],
    "model": ["base", "core"],
    "params": ["base", "core", "model"],
    "fx": ["base", "core", "dsp", "params"],
    "engine": ["base", "core", "dsp", "fx", "model", "params"],
    "edit": ["base", "core", "model", "params"],
    "audio": ["base", "core", "hal", "engine", "model"],
    "midi": ["base", "core", "hal", "engine"],
    "sync": ["base", "core", "hal", "engine"],
    "plugin": ["base", "core", "hal", "engine", "presets"],
    "services": ["base", "core", "hal", "model", "params", "edit", "dsp"],
    "domain": L0_4,
    "surface": ["base", "core", "hal", "boards", "domain"],
    "viewmodel": ["base", "core", "model", "params", "domain"],
    "gui": ["base", "core", "viewmodel", "params", "hal", "boards"],
    "app": L0_4 + ["boards", "domain", "surface", "viewmodel", "gui", "platform"],
}

INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"')


def module_of(rel: str) -> str:
    """Module key for a path relative to src/."""
    return rel.split("/")[0]


def deck_layer(target: str) -> str:
    """deck's include paths as the layer names of RULES."""
    if target.startswith(("deck/base/", "deck/os/")) or target == "deck/Config.h":
        return "base/" + target.split("/", 1)[1]
    for prefix, layer in (("deck/hal/", "hal/"), ("deck/boards/", "boards/"), ("deck/platforms/", "platform/"),
                          ("deck/render/", "gui/render/"), ("deck/audioio/", "audio/"), ("deck/midi/", "midi/"), ("deck/bootmenu/", "app/bootmenu/"),
                          ("deck/runtime/", "app/runtime/")):
        if target.startswith(prefix):
            return layer + target[len(prefix):]
    return target


def allowed(src_module: str, target: str) -> bool:
    target = deck_layer(target)
    if target == src_module or target.startswith(src_module + "/"):
        return True
    return any(target == r or target.startswith(r + "/") for r in RULES.get(src_module, []))


def main() -> int:
    errors = []
    for path in sorted(SRC.rglob("*")):
        if path.suffix not in (".h", ".cpp", ".inc", ".def") or not path.is_file():
            continue
        rel = path.relative_to(SRC).as_posix()
        mod = module_of(rel)
        text = path.read_text(errors="replace")
        for n, line in enumerate(text.splitlines(), 1):
            m = INCLUDE.match(line)
            if not m:
                continue
            inc = m.group(1)
            if "/" not in inc:  # a sibling header without a path (generated .inc next to the file)
                continue
            if not allowed(mod, inc):
                errors.append(f"src/{rel}:{n}: {mod} may not include {inc}")
    for e in errors:
        print(e)
    if errors:
        print(f"check-deps: {len(errors)} finding(s)", file=sys.stderr)
        return 1
    print("check-deps: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
