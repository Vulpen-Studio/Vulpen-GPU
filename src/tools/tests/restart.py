#!/usr/bin/env python3
"""Fail when quit restart loses an edit, or replays one a save wrote (V08).

quit restart carries the session into the new vulpen, which a person would not notice
going wrong (V08): an edit lost, or an edit a save already wrote replayed on its file.

A host view hosts a copy of the wave example and edits it; the wave is saved halfway, so
its file holds the edits before the save and the restart replays only those after it. A
second view is hosted, edited and closed again, by a line addressed to itself, so its
edits go with it and its host's lines stay. Then quit restart builds vulpen, which the
test's build finds built, and the new vulpen runs in the old one's place, replays what
the files do not hold, and counts the frames on: the probe prints rising frames across
the restart, and the run ends after the frames asked for in all. A save's edits replayed
on its file would refuse a node added twice; any refusal fails the test.

A run also leaves a mark in its start view's .vulpen folder while it runs, and takes it
away as it ends by itself, quit restart's run before the new vulpen starts, so a start
that finds the mark of a process gone knows the run before crashed, and the desks bring
the boxes' previews back off. Gone wrong, every start would seem to follow a crash, or
none would, and nothing says so: so neither vulpen here may leave its mark, nor the new
one take quit restart for a crash. Then a start that finds the mark while no run holds
the lock beside it says so, whether its process is gone or another process holds its
number since, as the test's own does; one that finds the lock held, as a run of the view
still living holds it and the test does here, says nothing; and each takes the mark
away again.

A stop from outside, as Ctrl+C, a logout or a shutdown asks one, is no crash either (not
on Windows here): a run of the wave sent a hang-up, which it started out ignoring, as
nohup starts it, then SIGINT, once its probe printed, must say the stop, end by itself
before its next frame, take its mark away, and end as SIGINT ends a process, which the
shell that started it reads a stop by.

Usage: python3 src/tools/tests/restart.py VULPEN
"""
import contextlib
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from harness import EXAMPLES, environment, matches, problems, run

SCRIPT = """\
view add wave wave/view.vlp
wave: node add group
wave: param set probe every 30
wave: view save
wave: param set wave speed 0.04
view add extra extra/view.vlp
extra: node add inside
extra: view close extra
view switch wave
quit restart
"""
# What the new vulpen replays: the host's lines and the wave's after its save, as typed.
REPLAYED = [re.compile(r"^view add wave .*wave/view\.vlp$"),
            re.compile(r"^wave: param set wave speed 0\.04$"),
            re.compile(r"^view add extra .*extra/view\.vlp$"),
            re.compile(r"^extra: view close extra$"),
            re.compile(r"^view switch wave$")]
# At 60 a second, time for the build before the run ends: with nothing to build, a second
# of Makefiles' or Ninja's, and ten to twenty of Visual Studio's on a laptop.
FRAMES = 3600 if os.name == "nt" else 600
STARTED = re.compile(r"\{run\} vulpen ")
FRAME = re.compile(r"probe: frame +(\d+):")
CRASHED = "did not end by itself"
STOPPED = "stop asked by SIGINT: the run ends as quit force ends it"
STOP_S = 60  # for the probe's first line and the stop's end, then the run is killed


@contextlib.contextmanager
def held(lock: Path):
    """The lock beside the mark, held as a run of the view holds it while it lives:
    shared, by flock; on Windows an open file alone keeps a start from opening it with
    no sharing, which it tries first."""
    with open(lock, "a+b") as handle:
        if os.name != "nt":
            import fcntl
            fcntl.flock(handle.fileno(), fcntl.LOCK_SH)
        yield


def stopped(vulpen: str, view: Path) -> list[str]:
    """What a run of view stopped from outside did wrong."""
    def started() -> None:
        signal.signal(signal.SIGINT, signal.SIG_DFL)
        signal.signal(signal.SIGHUP, signal.SIG_IGN)

    process = subprocess.Popen([vulpen, view, "--size", "64x64", "--log", "info"],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               text=True, errors="replace", env=environment(),
                               preexec_fn=started)
    stuck = threading.Timer(STOP_S, process.kill)
    stuck.start()
    said = []
    assert process.stdout is not None
    for line in process.stdout:
        said.append(line)
        if FRAME.search(line):
            process.send_signal(signal.SIGHUP)
            process.send_signal(signal.SIGINT)
            break
    said.append(process.communicate()[0])
    stuck.cancel()
    output = "".join(said)
    found = []
    if process.returncode != -signal.SIGINT:
        found.append(f"a run sent SIGINT ended with {process.returncode}, not by SIGINT")
    if STOPPED not in output or CRASHED in output or "{!!!}" in output:
        found.append("a run sent SIGINT did not say its stop, or crashed")
    if (view.parent / ".vulpen" / "running.ini").exists():
        found.append("a run sent SIGINT left its mark")
    return [f"{problem}:\n{output}" for problem in found]


def main() -> None:
    vulpen = sys.argv[1]
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(temporary)
        # Named wave, so it finds what the build made for the example.
        shutil.copytree(EXAMPLES / "wave", folder / "wave",
                        ignore=shutil.ignore_patterns(".vulpen"))
        (folder / "host").mkdir()
        (folder / "host" / "view.vlp").write_text("[manifest]\nversion = 1\n",
                                                  encoding="utf-8")
        (folder / "script.txt").write_text(SCRIPT, encoding="utf-8")
        code, output = run(vulpen, [folder / "host" / "view.vlp", "--source",
                                    folder / "script.txt", "--frames", FRAMES,
                                    "--log", "info"], timeout=300)
        replay = Path(vulpen).parent / "restart.log"
        lines = replay.read_text(encoding="utf-8").splitlines() if replay.exists() else []
        mark = folder / "host" / ".vulpen" / "running.ini"
        left = mark.exists()
        gone = subprocess.Popen([sys.executable, "-c", ""])
        gone.wait()
        # A mark of a process gone, of one running that holds no lock, and of a run
        # still living, which holds it: what the start said, and whether the mark is left.
        found = []
        for process, living in ((gone.pid, False), (os.getpid(), False),
                                (os.getpid(), True)):
            mark.parent.mkdir(exist_ok=True)
            mark.write_text(f"process = {process}\n", encoding="utf-8")
            lock = mark.with_name("running.lock")
            with held(lock) if living else contextlib.nullcontext():
                _, said = run(vulpen, [folder / "host" / "view.vlp", "--frames", 2,
                                       "--log", "info"])
            found.append((CRASHED in said, mark.exists()))
        stops = stopped(vulpen, folder / "wave" / "view.vlp") if os.name != "nt" else []
    frames = [int(frame) for frame in matches(FRAME, output)]
    failures = []
    if code != 0 or problems(output) or "{!!!}" in output:
        failures.append(f"the run failed with exit {code}")
    if len(STARTED.findall(output)) != 2 or "restarted: replayed" not in output:
        failures.append("no new vulpen ran in the old one's place")
    if len(lines) != len(REPLAYED) or not all(
            pattern.match(line) for pattern, line in zip(REPLAYED, lines)):
        failures.append("the replay is not the edits the files do not hold:\n  " +
                        "\n  ".join(lines))
    if not frames or frames != sorted(set(frames)) or frames[-1] < FRAMES - 60:
        failures.append(f"the frames did not count on across the restart: {frames}")
    if left or CRASHED in output:
        failures.append("a run left its mark, or the new vulpen took quit restart for a "
                        "crash")
    if found != [(True, False), (True, False), (False, False)]:
        failures.append(f"a start read a mark wrong (said, left: gone, a number held, "
                        f"a run living): {found}")
    failures += stops
    if failures:
        sys.exit("restart: " + "; ".join(failures) + f"\n{output}")


if __name__ == "__main__":
    main()
