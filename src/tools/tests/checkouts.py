#!/usr/bin/env python3
"""Fail when a second checkout of a view runs the first one's code (A02, V03).

Two checkouts of one repository, as a branch's worktree beside the main one, hold their
view in folders of one name, and a build tree holds one view of each name. Loaded once
the first was built, the second must build and run its own code, never the first's
modules, which the binder once took as built by their file times alone.

Two copies of the wave example, which needs no window, are made under one name in two
temporary folders, each probe printing its own word. The first is hosted and closed once
its probe prints, then the second is hosted, and the first probe line after that must be
the second's.

Usage: python3 src/tools/tests/checkouts.py VULPEN
"""
import os
import shutil
import sys
import tempfile
from pathlib import Path

from harness import EXAMPLES, ROOT
from soak import SWAP_TIMEOUT, Run  # a run whose lines are read as they come

CLI = ROOT / "src" / "runtime" / "recipes" / "vulpen" / "cli" / "view.vlp"
PROBE = Path("probe") / "Probe.cpp"
PRINTED = '"frame {:6}:"'  # how the probe begins each line, which a copy marks
SAID_TIMEOUT = 30  # seconds for a line a view prints every second


def checkout(folder: Path, word: str) -> Path:
    """A copy of wave in the folder, under the name every copy takes, printing the word."""
    view = folder / f"worktree-{os.getpid()}"
    shutil.copytree(EXAMPLES / "wave", view, ignore=shutil.ignore_patterns(".vulpen"))
    probe = view / PROBE
    text = probe.read_text(encoding="utf-8")
    if PRINTED not in text:
        sys.exit(f"{PROBE} no longer prints {PRINTED}; mark its line anew here")
    probe.write_text(text.replace(PRINTED, f'"{word} frame {{:6}}:"'), encoding="utf-8")
    return view


def said(run: Run, text: str, timeout: float) -> str:
    if text not in (line := run.wait_for(text, timeout)):
        sys.exit(f"no '{text}' but an error: {line.strip()}")
    return line


def probed(run: Run) -> str:
    """The next line a probe of either copy printed."""
    while not any(word in (line := said(run, " frame ", SWAP_TIMEOUT))
                  for word in ("first frame", "second frame")):
        pass
    return line


def main() -> None:
    with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
        one, two = checkout(Path(first), "first"), checkout(Path(second), "second")
        run = Run(sys.argv[1], [CLI, "--fps", 60, "--log", "info"], headless=True,
                  listen=True, typed=True)
        run.type(f"view load {one}")
        said(run, "first frame", SWAP_TIMEOUT)
        run.type(f"view close {one.name}")
        said(run, "closed view", SAID_TIMEOUT)
        run.type(f"view load {two}")
        line = probed(run)
        run.stop()
    if "second frame" not in line:
        sys.exit(f"the second checkout ran the first one's code: {line.strip()}")
    print(f"ran its own: {line.strip()}")


if __name__ == "__main__":
    main()
