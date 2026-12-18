#!/usr/bin/env python3
"""Fail when a run ended from outside ends otherwise than it should (RA04, RC09).

Ctrl+C and SIGTERM end a run as quit force does, by the same signal, and leave no mark
of a crash; a kill leaves the mark, so the next start says the run did not end by
itself; and two runs at once in one folder both end well. Each run is the CLI, up once
it wrote a log of its own, so the stop finds its frames running.

Usage: python3 src/tools/tests/ends.py VULPEN
"""
import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from harness import ROOT, environment, problems, unmark

CLI = ROOT / "src" / "runtime" / "recipes" / "vulpen" / "cli" / "view.vlp"
UNENDED = "did not end by itself"
UP_S = 60  # for a run to start and save its log, and to end
RUNS: list[subprocess.Popen] = []  # each run started, stopped at the end if it runs on


class Run:
    def __init__(self, folder: Path, name: str):
        self.said = folder / f"{name}.out"
        with self.said.open("w") as out:
            self.process = subprocess.Popen(
                [sys.argv[1], CLI, "--log", "info"], stdin=subprocess.PIPE, text=True,
                stdout=out, stderr=subprocess.STDOUT, env=environment(),
                preexec_fn=lambda: signal.signal(signal.SIGINT, signal.SIG_DFL))
        RUNS.append(self.process)
        up = folder / f"{name}.log"
        self.type(f"log save {up}")
        waited = time.monotonic() + UP_S
        while not up.exists() and self.process.poll() is None:
            if time.monotonic() > waited:
                sys.exit(f"ends: expected {name} to save its log within {UP_S} s")
            time.sleep(0.1)

    def type(self, line: str) -> None:
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()

    def end(self, how: signal.Signals | None = None) -> tuple[int, str]:
        """Its exit and what it said, stopped by how, else by quit force; its input
        held open till it ended, as an ended input would end it too."""
        if how is None:
            self.type("quit force")
        else:
            self.process.send_signal(how)
        try:
            code = self.process.wait(timeout=UP_S)
        except subprocess.TimeoutExpired:
            code = None
        self.process.stdin.close()
        said = self.said.read_text(errors="replace")
        if code is None:
            sys.exit(f"ends: expected the run to end within {UP_S} s, got:\n{said}")
        return code, said


def expect(what: str, held: bool, said: str) -> None:
    if not held or problems(said):
        sys.exit(f"ends: expected {what}, got:\n{said}")


def main() -> None:
    if os.name == "nt":
        print("skipped: Windows sends no SIGINT, SIGTERM or SIGKILL")
        return
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(temporary)
        try:
            for name, how in (("ctrl-c", signal.SIGINT), ("sigterm", signal.SIGTERM)):
                code, said = Run(folder, name).end(how)
                asked = f"stop asked by {how.name}" in said
                expect(f"{name} to end the run as quit force, by its signal",
                       code == -how and asked and UNENDED not in said, said)
            first, second = Run(folder, "first"), Run(folder, "second")
            for name, (code, said) in (("first", first.end()), ("second", second.end())):
                expect(f"the {name} of two runs at once to end 0", code == 0
                       and UNENDED not in said, said)
            killed = Run(folder, "killed")
            code, said = killed.end(signal.SIGKILL)
            expect("a run started after the others ended to end by the kill",
                   code == -signal.SIGKILL and UNENDED not in said, said)
            code, said = Run(folder, "after").end()
            expect("the start after a kill to say the run did not end by itself",
                   code == 0 and UNENDED in said, said)
        finally:
            # A run that never ended, and the mark of the one killed, if the start after
            # it failed to take it away.
            for process in RUNS:
                if process.poll() is None:
                    process.kill()
                    process.wait()
                unmark(CLI, process.pid)
    print("ends: Ctrl+C, SIGTERM, a kill and two runs at once each ended as they should")


if __name__ == "__main__":
    main()
