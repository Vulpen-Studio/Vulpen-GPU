#!/usr/bin/env python3
"""Where words stand in a folder's files, as one list the terminal and the editor show.

  search.py OUT DONE START FOLDER WORDS...

What the search part starts for each search line. Writes OUT, then DONE, each whole
through a file of another name renamed over it, so the part, which waits for DONE, never
reads half of either. OUT begins with a row counting what it found, then a row for each
place the WORDS, joined by single blanks, stand in a file, whatever their case: path:row,
from START, where vulpen started, as the terminal counts a path a press jumps to, two
blanks, and the row's words. git grep finds them, in the files git tracks and those it
does not track yet but would, never in what it ignores; outside a repository, in every
file of FOLDER. Binary files are passed over. A git that fails writes OUT saying so.
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

# What a search lists at most, so a search for a common word stays a list a person reads
# and a file the editor opens at once (A03): places in all, places in one file, and the
# characters of a row shown.
PLACES_MOST = 2000
PLACES_A_FILE = 50
ROW_MOST = 200


def git(folder: str, *words: str) -> subprocess.CompletedProcess:
    return subprocess.run(["git", "-C", folder, *words], capture_output=True, text=True,
                          encoding="utf-8", errors="replace")


def named(path: str, start: str) -> str:
    """A path from START, or whole where none leads there, as to another drive."""
    try:
        return Path(os.path.relpath(path, start)).as_posix()
    except ValueError:
        return Path(path).as_posix()


def places(start: str, folder: str, words: str) -> tuple[list[str], set[str], bool]:
    """Each place as path:row and its row, the files' order git's; the files they stand
    in; and whether more stood than the list holds."""
    top = git(folder, "rev-parse", "--show-toplevel")
    where = ["--untracked"] if top.returncode == 0 else ["--no-index"]
    root = top.stdout.strip() if top.returncode == 0 else folder
    process = subprocess.Popen(
        ["git", "-C", root, "grep", *where, "-n", "-I", "-i", "-F", "--full-name",
         "--no-color", "-m", str(PLACES_A_FILE), "-e", words],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding="utf-8",
        errors="replace")
    found: list[str] = []
    files: set[str] = set()
    more = False
    for line in process.stdout:
        path, row, text = (line.rstrip("\n").split(":", 2) + ["", ""])[:3]
        if len(found) == PLACES_MOST:
            more = True
            break
        text = text.strip()
        if len(text) > ROW_MOST:
            text = text[:ROW_MOST - 3] + "..."
        files.add(path)
        found.append(f"{named(os.path.join(root, path), start)}:{row}  {text}")
    if more:
        # The pipe shut first ends git at its next write: on Windows the git on the PATH
        # is a launcher, whose kill leaves the real git holding the pipes, blocked writing.
        process.stdout.close()
        process.kill()
    errors = process.stderr.read()
    if process.wait() not in (0, 1) and not more:  # 1: found nothing
        raise RuntimeError(errors.strip() or "git grep failed")
    return found, files, more


def written(path: Path, text: str) -> None:
    # Named by this run, so a search the part gave up on never writes into the next one's.
    temporary = path.with_name(f"{path.name}.{os.getpid()}")
    temporary.write_text(text, encoding="utf-8")
    temporary.replace(path)


def search(start: str, folder: str, words: str) -> str:
    found, paths, more = places(start, folder, words)
    if not found:
        return f'found no "{words}"\n'
    files = len(paths)
    head = (f'found "{words}" {len(found)} time{"" if len(found) == 1 else "s"} in '
            f'{files} file{"" if files == 1 else "s"}{", and more past them" if more else ""}:')
    return "\n".join([head, *found]) + "\n"


def main() -> None:
    if len(sys.argv) < 6:
        sys.exit(__doc__)
    out, done, start, folder = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], sys.argv[4]
    words = " ".join(sys.argv[5:])
    try:
        text = search(start, folder, words)
    except (RuntimeError, OSError) as failed:
        text = f"search: {failed}\n"
    written(out, text)
    written(done, "")


if __name__ == "__main__":
    main()
