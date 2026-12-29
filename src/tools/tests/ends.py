#!/usr/bin/env python3
"""Fail when a run ended from outside ends otherwise than it should (RA04, RC09).

Ctrl+C and SIGTERM end a run as quit force does, by the same signal, and leave no mark
of a crash; a kill leaves the mark, so the next start says the run did not end by
itself; a fault leaves its report in the run's log too, so the next start says what
crashed and names that log; and two runs at once in one folder both end well, the
second having said that the first runs. Each run is the CLI, up once it wrote a log of
its own, so the stop finds its frames running.

Usage: python3 src/tools/tests/ends.py VULPEN
"""
import os
import re
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from harness import ROOT, environment, problems, unmark

CLI = ROOT / "src" / "runtime" / "recipes" / "vulpen" / "cli" / "view.vlp"
UNENDED = "did not end by itself"
# What the start after a fault says: the node whose code ran as the signal came, if any.
CRASHED = re.compile(r"the last run of cli crashed(?: in node \S+)?: SIGSEGV, "
                     r"[^;]*sent by process \d+; ")
BESIDE = "another vulpen runs cli already, as process "
UP_S = 60  # for a run to start and save its log, and to end
RUNS: list[subprocess.Popen] = []  # each run started, stopped at the end if it runs on


class Run:
    def __init__(self, folder: Path, name: str, log: Path | None = None,
                 unread: bool = False):
        """log: the file the run keeps its log in, where a crash leaves its report.
        unread: its output goes into a pipe, whose reader goes once the run is up."""
        self.said = folder / f"{name}.out"
        kept = ["--log-file", str(log)] if log else []
        self.said.touch()
        reader, writer = os.pipe() if unread else (None, None)
        with os.fdopen(writer, "w") if unread else self.said.open("w") as out:
            self.process = subprocess.Popen(
                [sys.argv[1], CLI, "--log", "info", *kept], stdin=subprocess.PIPE,
                text=True,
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
        if unread:
            os.close(reader)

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
            kept = folder / "unread-run.log"
            unread = Run(folder, "unread", kept, unread=True)
            unread.type("view list")
            code = unread.process.wait(timeout=UP_S)
            said = kept.read_text(errors="replace")
            expect("a run whose output nobody reads any more to end as quit force, by "
                   "SIGPIPE",
                   code == -signal.SIGPIPE and "stop asked by SIGPIPE" in said, said)
            first, second = Run(folder, "first"), Run(folder, "second")
            code, said = first.end()
            expect("the first of two runs at once to end 0, having named no other",
                   code == 0 and UNENDED not in said and BESIDE not in said, said)
            code, said = second.end()
            named = [line for line in said.splitlines()
                     if f"{BESIDE}{first.process.pid}:" in line]
            if code != 0 or UNENDED in said or len(named) != 1 or problems(said):
                sys.exit(f"ends: expected the second of two runs at once to end 0, "
                         f"having said once that process {first.process.pid} runs, "
                         f"got:\n{said}")
            killed = Run(folder, "killed")
            code, said = killed.end(signal.SIGKILL)
            expect("a run started after the others ended to end by the kill",
                   code == -signal.SIGKILL and UNENDED not in said, said)
            code, said = Run(folder, "after").end()
            expect("the start after a kill to say the run did not end by itself",
                   code == 0 and UNENDED in said and not CRASHED.search(said), said)
            # A fault, sent as the system sends one. The run ends by it, or by what a
            # sanitizer makes of it; the start after says once what crashed, and where
            # the report is.
            report = folder / "faulted-run.log"
            code, said = Run(folder, "faulted", report).end(signal.SIGSEGV)
            if code == 0 or "crashed: SIGSEGV" not in report.read_text(errors="replace"):
                sys.exit(f"ends: expected a fault to end the run and leave its report in "
                         f"{report}, got {code}:\n{said}")
            code, said = Run(folder, "after-fault").end()
            named = [line for line in said.splitlines() if CRASHED.search(line)]
            if code != 0 or len(named) != 1 or problems(said) \
                    or report.name not in named[0]:
                sys.exit(f"ends: expected the start after a fault to say once what "
                         f"crashed and name {report}, got:\n{said}")
            code, said = Run(folder, "after-that").end()
            expect("the start after that to say nothing of a crash",
                   code == 0 and UNENDED not in said and not CRASHED.search(said),
                   said)
        finally:
            # A run that never ended, and the mark of the one killed, if the start after
            # it failed to take it away.
            for process in RUNS:
                if process.poll() is None:
                    process.kill()
                    process.wait()
                unmark(CLI, process.pid)
    print("ends: Ctrl+C, SIGTERM, an output nobody reads, a kill, a fault and two runs at once each ended as "
          "they should")


if __name__ == "__main__":
    main()
