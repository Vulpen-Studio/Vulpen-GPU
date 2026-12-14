#!/usr/bin/env python3
"""Fail when a run that fails leaves a log nobody can tell the failure from (RC09).

wave runs headless at the default level with a file for its log, and a script whose
second line puts a node in error, so the run ends failing. The terminal must stay as
quiet as ever, and the file must hold what a person on another machine reads it by: the
machine and the GPU's driver at its start, info lines past the terminal's level, the
last lines at every level, and the session's lines, which source replays.

Then, where a signal can be sent (not Windows), wave runs till its probe has printed and
is sent SIGSEGV, as a fault in a node's code would meet one: the run must end, and its
file must name the crash and a frame of its stack, then its last lines. A sanitizer's
report of that crash is no problem here, as it is the crash asked for. A run that has
not ended a minute after the signal is killed, so no later test finds it running.
--no-crash leaves the crash out, as tests.cmake gives it to the tsan build:
ThreadSanitizer holds a signal sent from outside back till a call it intercepts, where
the handler can wait on a lock that thread holds.

Usage: python3 src/tools/tests/logs.py VULPEN [--no-crash]
"""
import os
import signal
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from harness import EXAMPLES, environment, problems, run, unmark

WAVE = EXAMPLES / "wave" / "view.vlp"
LINES = "node set wave param=amplitude=2.0\nnode set probe param=every=x\n"
SESSION = "the session's lines, which source replays:"
# What the file must hold, by why.
FILED = {
    "the machine, at its start": "GiB of memory",
    "the GPU's driver and memory": "{gpu} driver ",
    "an info line the terminal does not show": "{nod} wave: pipeline from Wave.comp",
    "the last lines": "the run failed; its last lines, at every level, led there:",
    "a debug line among them": " debug {run} command: node set probe param=every=x",
    "the session's lines": SESSION,
}


def failed_run(vulpen: str, folder: Path) -> list[str]:
    script = folder / "lines.txt"
    script.write_text(LINES)
    log = folder / "run.log"
    code, output = run(vulpen, [WAVE, "--frames", 10, "--size", "64x64",
                                "--source", script, "--log-file", log])
    found = problems(output)
    if code != 1:
        found.append(f"expected exit 1, got {code}:\n{output}")
    if FILED["an info line the terminal does not show"] in output:
        found.append(f"the terminal shows an info line at the default level:\n{output}")
    text = log.read_text(errors="replace") if log.exists() else ""
    found += [f"the file lacks {why}: {held!r}" for why, held in FILED.items()
              if held not in text]
    session = text.split(SESSION)[-1]
    found += [f"the session's lines lack {line!r}" for line in LINES.splitlines()
              if line not in session]
    return found


CRASHED = {
    "the machine, at its start": "GiB of memory",
    "what crashed": "{!!!} crashed: SIGSEGV",
    "a frame of its stack": "\n                           #1 ",
    "the last lines": "the run failed; its last lines, at every level, led there:",
    "an info line among them": " info  {nod} probe: pipeline from Probe.comp",
}
STARTED_S = 60  # for the probe's first line, and then for the crash to end the run


def crashed_run(vulpen: str, folder: Path) -> list[str]:
    log = folder / "crash.log"
    process = subprocess.Popen([vulpen, WAVE, "--size", "64x64", "--log-file", log],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               text=True, errors="replace", env=environment())
    stuck = threading.Timer(STARTED_S, process.kill)
    stuck.start()
    printed = []
    assert process.stdout is not None
    for line in process.stdout:
        printed.append(line)
        if "{out} probe: frame" in line:
            break
    stuck.cancel()
    process.send_signal(signal.SIGSEGV)
    try:
        rest, _ = process.communicate(timeout=STARTED_S)
    except subprocess.TimeoutExpired:
        process.kill()
        rest, _ = process.communicate()
        return [f"a run sent SIGSEGV had not ended {STARTED_S} s later:\n"
                f"{''.join(printed)}{rest}"]
    output = "".join(printed) + rest
    unmark(WAVE, process.pid)
    found = []
    if process.returncode == 0:
        found.append(f"a run sent SIGSEGV ended with exit 0:\n{output}")
    text = log.read_text(errors="replace") if log.exists() else ""
    found += [f"the crash's file lacks {why}: {held!r}\n{text}"
              for why, held in CRASHED.items() if held not in text]
    return found


def main() -> int:
    with tempfile.TemporaryDirectory() as folder:
        found = failed_run(sys.argv[1], Path(folder))
        if os.name != "nt" and "--no-crash" not in sys.argv[2:]:
            found += crashed_run(sys.argv[1], Path(folder))
    for problem in found:
        print(problem)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
