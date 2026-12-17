#!/usr/bin/env python3
"""What changed in a git tree since its last commit, as one diff the editor shows; or
what a git line said, as a shell in the folder would show it.

  changes.py OUT DONE START FOLDER [PATH...]
  changes.py git OUT DONE FOLDER LINE

What the changes part starts for each diff line. Writes OUT, then DONE, each whole
through a file of another name renamed over it, so the part, which waits for DONE, never
reads half of either. OUT begins with a row for each file changed, as path:row at its
first change, from START, where vulpen started, as the terminal counts a path a press
jumps to, which the part lists there; then git diff against HEAD, staged or not; then
each file git does not track yet, as added whole. Only the PATHs given, when any. A
FOLDER outside a repository, or a git that fails, writes OUT saying so.

What the changes part starts for each git line: runs git in FOLDER with LINE's words,
parted as a shell parts them, so quotes keep a commit message's words together; writes
what it printed, output and errors as they came, up to PRINTED_MOST, to OUT, then git's
exit code to DONE.
"""
from __future__ import annotations

import os
import re
import shlex
import signal
import subprocess
import sys
import threading
from pathlib import Path

# A file's first change in a diff: the file, then its first hunk's start in the new text.
FILE = re.compile(r"^diff --git a/.* b/(.*)$")
HUNK = re.compile(r"^@@ -\d+(?:,\d+)? \+(\d+)")


# What a git line runs with, as a shell's git would but for asking: no terminal of its
# own, so a password or a passphrase it would ask for fails it rather than waiting on the
# terminal vulpen started from; an editor that keeps what git proposes, so a merge's or a
# revert's message goes as git wrote it and a commit with no -m stops on its empty one;
# none for an interactive rebase's list, which refuses it; no pager. Stopped past ten
# minutes, as a push hung on the network would hold the part's next git (A03).
GIT_ENVIRONMENT = {"GIT_TERMINAL_PROMPT": "0", "GIT_EDITOR": "true",
                   "GIT_SEQUENCE_EDITOR": "false", "GIT_PAGER": "cat", "PAGER": "cat"}
GIT_SECONDS = 600
# What of a git line's output OUT keeps, in characters, so a line as git log -p, which
# prints tens of MB in a large repository, stays a file the part reads in a frame and the
# editor opens at once (A03). Past it the rows are counted, not kept, and git runs to its
# end: one stopped midway, as git add -v of many files, would leave its lock behind.
PRINTED_MOST = 1 << 21


def words_of(line: str) -> list[str]:
    """A git line's words, parted as a shell parts them, quotes keeping words together.
    On Windows a backslash parts a path, as Explorer shows one, so it escapes nothing."""
    lexer = shlex.shlex(line, posix=True)
    lexer.whitespace_split = True
    lexer.commenters = ""
    if os.name == "nt":
        lexer.escape = ""
    return list(lexer)


def stop(process: subprocess.Popen, stopped: threading.Event) -> None:
    """Ends a git line past its time, with what it started, as ssh for a push, which would
    hold its output open: its session apart, where it has one."""
    stopped.set()
    try:
        if os.name != "nt":
            os.killpg(process.pid, signal.SIGKILL)
        else:
            process.kill()
    except ProcessLookupError:
        pass  # it ended meanwhile


def git_line(folder: str, line: str) -> tuple[str, int]:
    """What git printed for the line's words, up to PRINTED_MOST, and how it ended."""
    try:
        words = words_of(line)
    except ValueError as wrong:
        return f"git {line}: {wrong}\n", 2
    apart = {"start_new_session": True} if os.name != "nt" else {}
    try:
        process = subprocess.Popen(["git", *words], cwd=folder, stdin=subprocess.DEVNULL,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   text=True, encoding="utf-8", errors="replace",
                                   env={**os.environ, **GIT_ENVIRONMENT}, **apart)
    except OSError as failed:
        return f"git: {failed}\n", 127
    stopped = threading.Event()
    timer = threading.Timer(GIT_SECONDS, stop, (process, stopped))
    timer.start()
    printed: list[str] = []
    kept = dropped = 0
    for row in process.stdout:
        if kept + len(row) <= PRINTED_MOST:
            printed.append(row)
            kept += len(row)
        else:
            dropped += 1
    code = process.wait()
    timer.cancel()
    if dropped:
        printed.append(f"and {dropped} rows more, past {PRINTED_MOST >> 20} MB, left out "
                       "here: run it in a shell to read them all\n")
    if stopped.is_set():
        return f"{''.join(printed)}stopped after {GIT_SECONDS // 60} minutes\n", 124
    return "".join(printed), code


def git(root: str, *words: str, ok: tuple[int, ...] = (0,)) -> str:
    done = subprocess.run(["git", "-C", root, *words], capture_output=True, text=True,
                          encoding="utf-8", errors="replace")
    if done.returncode not in ok:
        raise RuntimeError(done.stderr.strip() or f"git {words[0]} ended with {done.returncode}")
    return done.stdout


def named(path: str, start: str) -> str:
    """A path from START, or whole where none leads there, as to another drive."""
    try:
        return Path(os.path.relpath(path, start)).as_posix()
    except ValueError:
        return Path(path).as_posix()


def rows(diff: str, root: str, start: str) -> list[str]:
    """Each file the diff changes, at its first change, from START: a new file at row 1."""
    found: list[str] = []
    name = None
    for line in diff.splitlines():
        if file := FILE.match(line):
            name = file.group(1)
        elif name and (hunk := HUNK.match(line)):
            found.append(f"{named(os.path.join(root, name), start)}:{max(int(hunk.group(1)), 1)}")
            name = None
    return found


def written(path: Path, text: str) -> None:
    # Named by this run, so one the part gave up on never writes into the next one's.
    temporary = path.with_name(f"{path.name}.{os.getpid()}")
    temporary.write_text(text, encoding="utf-8")
    temporary.replace(path)


def changes(start: str, folder: str, paths: list[str]) -> str:
    root = git(folder, "rev-parse", "--show-toplevel").strip()
    diff = git(root, "diff", "HEAD", "--no-color", "--", *paths)
    untracked = git(root, "ls-files", "--others", "--exclude-standard", "-z", "--", *paths)
    for name in filter(None, untracked.split("\0")):
        diff += git(root, "diff", "--no-index", "--no-color", "--", os.devnull, name,
                    ok=(0, 1))
    if not diff:
        return "nothing changed since the last commit\n"
    files = rows(diff, root, start)
    head = f"{len(files)} file{'' if len(files) == 1 else 's'} changed since the last commit:"
    return "\n".join([head, *files, "", diff])


def main() -> None:
    if sys.argv[1:2] == ["git"]:
        if len(sys.argv) != 6:
            sys.exit(__doc__)
        said, code = git_line(sys.argv[4], sys.argv[5])
        written(Path(sys.argv[2]), said)
        written(Path(sys.argv[3]), f"{code}\n")
        return
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    out, done, start, folder = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], sys.argv[4]
    try:
        text = changes(start, folder, sys.argv[5:])
    except (RuntimeError, OSError) as failed:
        text = f"diff: {failed}\n"
    written(out, text)
    written(done, "")


if __name__ == "__main__":
    main()
