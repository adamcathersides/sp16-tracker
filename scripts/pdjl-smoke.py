#!/usr/bin/env python3
"""Check FreeSP's Pro DJ Link follower against simulated CDJs on loopback."""

import argparse
from contextlib import contextmanager
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time


@contextmanager
def launch(command, log, **kwargs):
    with log.open("w", encoding="utf-8") as output:
        with subprocess.Popen(command, stdout=output, stderr=subprocess.STDOUT, **kwargs) as process:
            try:
                yield process
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=3)
                    except subprocess.TimeoutExpired:
                        process.kill()


def wait_for_listener(app, app_log):
    deadline = time.monotonic() + 10
    while "PRO DJ LINK: listening" not in app_log.read_text(encoding="utf-8", errors="replace"):
        if app.poll() is not None or time.monotonic() >= deadline:
            raise RuntimeError("FreeSP's Pro DJ Link listener did not start")
        time.sleep(0.1)


def expect_sync(app, log, bench, player, bpm, timeout=4):
    deadline = time.monotonic() + timeout
    expected = re.compile(
        rf"PRO DJ LINK: [1-9][0-9]* packets, master {player}\r?\n"
        rf"External sync: {bpm}\.00 bpm, available"
    )
    with log.open(encoding="utf-8", errors="replace") as stream:
        stream.seek(0, 2)
        seen = ""
        while time.monotonic() < deadline:
            if app.poll() is not None or bench.poll() is not None:
                raise RuntimeError("FreeSP or Deckbench exited during the scenario")
            app.stdin.write("midi\n")
            app.stdin.flush()
            time.sleep(0.15)
            seen = (seen + stream.read())[-8192:]
            if expected.search(seen):
                print(f"Player {player}: FreeSP follows {bpm} BPM", flush=True)
                return
    raise RuntimeError(f"FreeSP did not follow player {player} at {bpm} BPM")


def read_phase(app, stream):
    app.stdin.write("link-phase\n")
    app.stdin.flush()
    deadline = time.monotonic() + 1
    while time.monotonic() < deadline:
        line = stream.readline()
        if line.startswith("Link phase: "):
            playing, transport, master = line.split()[2:]
            return playing == "1", float(transport), float(master)
        if line.startswith("Link phase unavailable"):
            return None
        if app.poll() is not None:
            break
        if not line:
            time.sleep(0.01)
    raise RuntimeError("FreeSP did not report link phase")


def expect_phase(app, log, mode):
    with log.open(encoding="utf-8", errors="replace") as stream:
        # Let the initial status-only grid give way to a full bar of beat packets.
        time.sleep(2.2)
        stream.seek(0, 2)
        # Start about 1.3 beats into the master's bar. That gives the
        # transport both a fractional beat offset and a different beat in bar.
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            phase = read_phase(app, stream)
            if phase and 1.23 <= phase[2] % 4 < 1.39:
                app.stdin.write("play\n")
                app.stdin.flush()
                break
            time.sleep(0.04)
        else:
            raise RuntimeError("FreeSP did not see the master's second beat")

        # Sample over multiple beats once the transport has had time to align.
        time.sleep(0.6)
        matches = 0
        errors = []
        for _ in range(8):
            phase = read_phase(app, stream)
            if phase is None or not phase[0]:
                raise RuntimeError(f"{mode}: FreeSP did not keep playing with a valid grid")
            _, transport, master = phase
            beat_error = abs(math.remainder(transport - master, 1))
            bar_error = abs(math.remainder(transport - master, 4))
            if mode == "BPM":
                aligned = beat_error > 0.08
            elif mode == "BEAT":
                aligned = beat_error < 0.08 and bar_error > 0.75
            else:
                aligned = bar_error < 0.08
            matches += aligned
            errors.append(f"{beat_error:.3f}/{bar_error:.3f}")
            time.sleep(0.23)
        if matches < 5:
            raise RuntimeError(f"{mode}: beat/bar errors across eight samples: {', '.join(errors)}")
    print(f"{mode}: FreeSP transport phase matches the expected behavior ({matches}/8 samples)", flush=True)


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""Run on Linux with a Deckbench checkout and free Pro DJ Link UDP ports.
Use Deckbench v0.7.0 for the documented scenario.
The test uses silent audio and a temporary data directory. It checks tempo
changes, master handoff, and transport phase in BPM, BEAT, and BAR modes.

Example:
  python3 scripts/pdjl-smoke.py ../deckbench build/linux-gcc/src/app/sp16-tracker --display=none""",
    )
    parser.add_argument("deckbench", type=Path, help="Deckbench checkout")
    parser.add_argument("app", nargs=argparse.REMAINDER, help="FreeSP binary or launch command")
    args = parser.parse_args()
    if not args.app:
        parser.error("give the FreeSP launch command after the Deckbench checkout")

    with tempfile.TemporaryDirectory(prefix="freesp-link-") as directory:
        work = Path(directory)
        system = work / "data" / "System"
        system.mkdir(parents=True)
        (system / "settings.txt").write_text(
            "midi.syncSource 0 2\npdjl.master 0 0\npdjl.syncMode 0 0\n", encoding="utf-8"
        )
        scenario = work / "scenario.json"
        scenario.write_text(json.dumps({"name": "FreeSP follows the tempo master", "steps": [
            {"at": 0, "deck": 1, "do": "on"},
            {"at": 0, "deck": 1, "do": "load", "id": 101, "bpm": 120},
            {"at": 0, "deck": 1, "do": "play"},
            {"at": 0, "deck": 1, "do": "master"},
            {"at": 5, "deck": 1, "do": "tempo", "bpm": 128},
            {"at": 10, "deck": 2, "do": "on"},
            {"at": 10, "deck": 2, "do": "load", "id": 102, "bpm": 124},
            {"at": 10, "deck": 2, "do": "play"},
            {"at": 10, "deck": 2, "do": "master"},
            {"at": 15, "do": "expect_deck", "deck": 2, "match": {"master": True}},
        ]}), encoding="utf-8")
        app_log = work / "freesp.log"
        bench_log = work / "deckbench.log"
        app_command = [*args.app, "--console=1", f"--data_dir={system.parent}", "--audio_device=null"]
        bench_command = [
            sys.executable, "-m", "deckbench", "--decks", "2", "--profile", "cdj-2000nxs2",
            "--http-port", "-1", "--scenario", str(scenario), "--then-exit",
        ]
        try:
            with launch(app_command, app_log, stdin=subprocess.PIPE, text=True) as app:
                wait_for_listener(app, app_log)
                with launch(bench_command, bench_log, cwd=args.deckbench) as bench:
                    started = time.monotonic()
                    for offset, player, bpm in [(0, 1, 120), (5, 1, 128), (10, 2, 124)]:
                        time.sleep(max(0, started + offset - time.monotonic()))
                        expect_sync(app, app_log, bench, player, bpm)
                    if bench.wait(timeout=10) != 0:
                        raise RuntimeError("Deckbench scenario failed")
            scenario.write_text(json.dumps({"name": "FreeSP phase alignment", "steps": [
                {"at": 0, "deck": 1, "do": "on"},
                {"at": 0, "deck": 1, "do": "load", "id": 101, "bpm": 120},
                {"at": 0, "deck": 1, "do": "play"},
                {"at": 0, "deck": 1, "do": "master"},
                {"at": 12, "do": "expect_deck", "deck": 1, "match": {"master": True}},
            ]}), encoding="utf-8")
            for index, mode in enumerate(("BPM", "BEAT", "BAR")):
                (system / "settings.txt").write_text(
                    f"midi.syncSource 0 2\npdjl.master 0 0\npdjl.syncMode 0 {index}\n", encoding="utf-8"
                )
                with launch(app_command, app_log, stdin=subprocess.PIPE, text=True) as app:
                    wait_for_listener(app, app_log)
                    with launch(bench_command, bench_log, cwd=args.deckbench) as bench:
                        expect_sync(app, app_log, bench, 1, 120, timeout=5)
                        expect_phase(app, app_log, mode)
        except (RuntimeError, OSError, subprocess.TimeoutExpired) as error:
            print(error, file=sys.stderr)
            for log in (app_log, bench_log):
                if log.exists():
                    print(log.read_text(encoding="utf-8", errors="replace")[-6000:], file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
