#!/usr/bin/env python3
"""Fail when a run that fails leaves a log nobody can tell the failure from (RC09).

wave runs headless at the default level with a file for its log, and a script whose
second line puts a node in error, so the run ends failing. The terminal must stay as
quiet as ever, and the file must hold what a person on another machine reads it by: the
machine and the GPU's driver at its start, info lines past the terminal's level, the
last lines at every level, and the session's lines, which source replays.

Usage: python3 src/tools/tests/logs.py VULPEN
"""
import sys
import tempfile
from pathlib import Path

from harness import EXAMPLES, problems, run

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


def main() -> int:
    with tempfile.TemporaryDirectory() as folder:
        found = failed_run(sys.argv[1], Path(folder))
    for problem in found:
        print(problem)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
