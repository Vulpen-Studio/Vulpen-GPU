#!/usr/bin/env python3
"""What changed in a git tree since its last commit, as one diff the editor shows.

  changes.py OUT DONE FOLDER [PATH...]

What the changes part starts for each diff line. Writes OUT, then DONE, each whole
through a file of another name renamed over it, so the part, which waits for DONE, never
reads half of either. OUT begins with a row for each file changed, as path:row at its
first change, from the tree's top, which the part lists in the terminal for a press to
jump to; then git diff against HEAD, staged or not; then each file git does not track
yet, as added whole. Only the PATHs given, when any. A FOLDER outside a repository, or a
git that fails, writes OUT saying so.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path

# A file's first change in a diff: the file, then its first hunk's start in the new text.
FILE = re.compile(r"^diff --git a/.* b/(.*)$")
HUNK = re.compile(r"^@@ -\d+(?:,\d+)? \+(\d+)")


def git(root: str, *words: str, ok: tuple[int, ...] = (0,)) -> str:
    done = subprocess.run(["git", "-C", root, *words], capture_output=True, text=True,
                          encoding="utf-8", errors="replace")
    if done.returncode not in ok:
        raise RuntimeError(done.stderr.strip() or f"git {words[0]} ended with {done.returncode}")
    return done.stdout


def rows(diff: str) -> list[str]:
    """Each file the diff changes, at its first change: a new file at row 1."""
    found: list[str] = []
    name = None
    for line in diff.splitlines():
        if file := FILE.match(line):
            name = file.group(1)
        elif name and (hunk := HUNK.match(line)):
            found.append(f"{name}:{max(int(hunk.group(1)), 1)}")
            name = None
    return found


def written(path: Path, text: str) -> None:
    temporary = path.with_name(path.name + ".new")
    temporary.write_text(text, encoding="utf-8")
    temporary.replace(path)


def changes(folder: str, paths: list[str]) -> str:
    root = git(folder, "rev-parse", "--show-toplevel").strip()
    diff = git(root, "diff", "HEAD", "--no-color", "--", *paths)
    untracked = git(root, "ls-files", "--others", "--exclude-standard", "-z", "--", *paths)
    for name in filter(None, untracked.split("\0")):
        diff += git(root, "diff", "--no-index", "--no-color", "--", os.devnull, name,
                    ok=(0, 1))
    if not diff:
        return "nothing changed since the last commit\n"
    files = rows(diff)
    head = f"{len(files)} file{'' if len(files) == 1 else 's'} changed since the last commit:"
    return "\n".join([head, *files, "", diff])


def main() -> None:
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    out, done, folder, paths = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], sys.argv[4:]
    try:
        text = changes(folder, paths)
    except (RuntimeError, OSError) as failed:
        text = f"diff: {failed}\n"
    written(out, text)
    written(done, "")


if __name__ == "__main__":
    main()
