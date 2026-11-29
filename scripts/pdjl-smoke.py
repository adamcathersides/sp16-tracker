#!/usr/bin/env python3
"""Check FreeSP's Pro DJ Link follower against simulated CDJs on loopback."""

import argparse
from contextlib import contextmanager
import json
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


def expect_sync(app, log, bench, player, bpm):
    deadline = time.monotonic() + 4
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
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
                deadline = time.monotonic() + 10
                while "PRO DJ LINK: listening" not in app_log.read_text(encoding="utf-8", errors="replace"):
                    if app.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError("FreeSP's Pro DJ Link listener did not start")
                    time.sleep(0.1)
                with launch(bench_command, bench_log, cwd=args.deckbench) as bench:
                    started = time.monotonic()
                    for offset, player, bpm in [(0, 1, 120), (5, 1, 128), (10, 2, 124)]:
                        time.sleep(max(0, started + offset - time.monotonic()))
                        expect_sync(app, app_log, bench, player, bpm)
                    if bench.wait(timeout=10) != 0:
                        raise RuntimeError("Deckbench scenario failed")
        except (RuntimeError, OSError, subprocess.TimeoutExpired) as error:
            print(error, file=sys.stderr)
            for log in (app_log, bench_log):
                if log.exists():
                    print(log.read_text(encoding="utf-8", errors="replace")[-6000:], file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
