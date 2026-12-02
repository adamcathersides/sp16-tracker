#!/usr/bin/env python3
"""deck's layer and neutrality rules on every C++ file of include/, src/ and platforms/.

  tools/lint/check-deck.py          exit 1 and list every finding

  layers   base (+ the OS boundary) < hal < boards, render < platforms; midi stands alone, bootmenu needs base only,
           runtime sits on the boards: a file includes only its own layer and the ones below.
           platforms/shared stays board-neutral and OS-neutral (no boards, no platforms/shared/linux); a platform
           includes platforms/shared and its own folder, never another platform's (pi5 reuses platforms/linux).
  neutral  deck carries no app's name ("freesp16"): an app names itself at run time (deck::hal::AppIdentity).
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"')
APP_NAME = re.compile(r"freesp16", re.IGNORECASE)

BASE = ("deck/base/", "deck/os/", "deck/Config.h")
HAL = BASE + ("deck/hal/",)
BOARDS = HAL + ("deck/boards/",)
RENDER = HAL + ("deck/render/",)
MIDI = ("deck/midi/",)
BOOTMENU = BASE + ("deck/bootmenu/",)
RUNTIME = BOARDS + ("deck/runtime/",)


def layer(rel: str):
    """(name, allowed include prefixes) of a file relative to the repository root."""
    p = rel.split("/")
    if p[0] == "include":
        area = p[2] if len(p) > 2 else ""
        return {"base": ("base", BASE), "os": ("base", BASE), "hal": ("hal", HAL),
                "boards": ("boards", BOARDS), "render": ("render", RENDER),
                "midi": ("midi", MIDI), "bootmenu": ("bootmenu", BOOTMENU),
                "runtime": ("runtime", RUNTIME)}.get(area, ("deck", BOARDS))
    if p[0] == "src":
        return {"base": ("base", BASE), "os": ("base", BASE), "hal": ("hal", HAL),
                "boards": ("boards", BOARDS), "render": ("render", RENDER), "bootmenu": ("bootmenu", BOOTMENU),
                "runtime": ("runtime", RUNTIME)}[p[1]]
    if p[0] == "platforms":
        if p[1] == "shared" and len(p) > 2 and p[2] == "linux":
            return "platforms/shared/linux", HAL + ("platforms/shared/",)
        if p[1] == "shared":
            return "platforms/shared", HAL + ("platforms/shared/",)
        # pi5 is the Linux desktop's audio, MIDI and power with its own screen and inputs: it reuses platforms/linux.
        reuse = ("platforms/linux/",) if p[1] == "pi5" else ()
        return f"platforms/{p[1]}", BOARDS + ("platforms/shared/", f"platforms/{p[1]}/") + reuse
    return None


def main() -> int:
    findings = []
    for top in ("include", "src", "platforms"):
        for path in sorted((ROOT / top).rglob("*")):
            if path.suffix not in (".h", ".cpp") or not path.is_file():
                continue
            rel = path.relative_to(ROOT).as_posix()
            name, allowed = layer(rel)
            text = path.read_text(errors="replace")
            if APP_NAME.search(text):
                findings.append(f"{rel}: names an app (deck stays app-neutral: deck::hal::AppIdentity)")
            for n, line in enumerate(text.splitlines(), 1):
                m = INCLUDE.match(line)
                if not m or "/" not in m.group(1):
                    continue
                inc = m.group(1)
                if name == "platforms/shared" and inc.startswith("platforms/shared/linux/"):
                    findings.append(f"{rel}:{n}: platforms/shared may not include {inc}")
                elif not any(inc == a or inc.startswith(a) for a in allowed):
                    findings.append(f"{rel}:{n}: {name} may not include {inc}")
    for f in findings:
        print(f)
    if findings:
        print(f"check-deck: {len(findings)} finding(s)", file=sys.stderr)
        return 1
    print("check-deck: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
