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
what it printed, output and errors as they came, to OUT, then git's exit code to DONE.
"""
from __future__ import annotations

import os
import re
import shlex
import subprocess
import sys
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


def git_line(folder: str, line: str) -> tuple[str, int]:
    """What git printed for the line's words, and how it ended."""
    try:
        words = shlex.split(line)
    except ValueError as wrong:
        return f"git {line}: {wrong}\n", 2
    apart = {"start_new_session": True} if os.name != "nt" else {}
    try:
        done = subprocess.run(["git", *words], cwd=folder, stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                              encoding="utf-8", errors="replace", timeout=GIT_SECONDS,
                              env={**os.environ, **GIT_ENVIRONMENT}, **apart)
    except subprocess.TimeoutExpired as stopped:
        printed = stopped.output or ""
        if isinstance(printed, bytes):
            printed = printed.decode("utf-8", "replace")
        return f"{printed}stopped after {GIT_SECONDS // 60} minutes\n", 124
    except OSError as failed:
        return f"git: {failed}\n", 127
    return done.stdout, done.returncode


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
