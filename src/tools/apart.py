"""What the scripts a part of Vulpen runs apart share, as shared/Apart.h runs them: git
for changes.py, search.py and git-status.py, a path as the terminal names it, and a file
written whole."""
from __future__ import annotations

import os
import subprocess
import threading
import time
from pathlib import Path

# A git stopped past this, as one hung on a folder that stopped answering, so every run
# ends, written, and the part, which starts another when one never comes, never gathers
# runs that go on (A03).
GIT_SECONDS = 60
# On Windows a rename over a file another program has open fails, as the part's read of
# what was written last may be at that moment: tried again for a second in all, longer
# than such a read takes, rather than ending with nothing written.
REPLACE_TRIES = 50
REPLACE_PAUSE = 0.02  # seconds


def git_bytes(folder: str, *words: str, ok: tuple[int, ...] = (0,), given: bytes = b"") -> bytes:
    """What git printed, run in FOLDER with GIVEN as its input; raises RuntimeError saying
    why it failed. git takes no lock it may go without, so a git a person runs meanwhile
    never finds the index locked by this one."""
    try:
        done = subprocess.run(["git", "--no-optional-locks", "-C", folder, *words],
                              capture_output=True, input=given, timeout=GIT_SECONDS)
    except subprocess.TimeoutExpired:
        raise RuntimeError(f"git {words[0]} ran past {GIT_SECONDS} s, so it was stopped") \
            from None
    if done.returncode not in ok:
        raise RuntimeError(done.stderr.decode("utf-8", "replace").strip()
                           or f"git {words[0]} ended with {done.returncode}")
    return done.stdout


def git(folder: str, *words: str, ok: tuple[int, ...] = (0,)) -> str:
    """The same as text, its rows ending in \\n on every system."""
    said = git_bytes(folder, *words, ok=ok).decode("utf-8", "replace")
    return said.replace("\r\n", "\n").replace("\r", "\n")


def named(path: str, start: str) -> str:
    """A path from START, or whole where none leads there, as to another drive."""
    try:
        return Path(os.path.relpath(path, start)).as_posix()
    except ValueError:
        return Path(path).as_posix()


def written(path: Path, text: str) -> None:
    """The file whole, by one of another name renamed over it, so the part never reads
    half of it. Its rows end in \\n on every system, as the part splits them there; bytes
    of no letter, as surrogateescape reads them, go as they came."""
    # Named by this run, so two that write one file never write into each other's.
    temporary = path.with_name(f"{path.name}.{os.getpid()}")
    temporary.write_text(text, encoding="utf-8", errors="surrogateescape", newline="\n")
    for tried in range(1, REPLACE_TRIES + 1):
        try:
            temporary.replace(path)
            return
        except PermissionError:
            if tried == REPLACE_TRIES:
                raise
            time.sleep(REPLACE_PAUSE)


def stop_after(seconds: int, out: Path, line: str) -> None:
    """Ends this script once the seconds are over, OUT saying so, before the part gives
    it up: so one never writes over what the next found."""
    def stop() -> None:
        written(out, f"{line}: git ran past {seconds} s, so it was stopped\n")
        os._exit(1)

    timer = threading.Timer(seconds, stop)
    timer.daemon = True
    timer.start()
