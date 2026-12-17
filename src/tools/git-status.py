#!/usr/bin/env python3
"""What git says of the files a remote lacks, in the repositories holding some folders.

  git-status.py OUT FOLDER...

What the git-status part starts every few seconds, for the tree and the graph to mark.
Writes OUT whole, through a file of another name renamed over it, so the part never
reads half of it: a row a file or a folder, by its absolute path from the FOLDER as
given, joined by /: `changed PATH` for a file edited or staged since the last commit, or
changed by a commit no remote holds; `untracked PATH` for one git tracks not, ignored
ones aside; and the same for each folder holding either, up to the repository's top,
changed over untracked. A file gone has no row. A FOLDER in no repository adds none; a
git that fails, or runs past a minute, adds `error TEXT`. git takes no lock it may go
without, so a git a person runs meanwhile never finds the index locked by this one.
"""
from __future__ import annotations

import os
import subprocess
import sys
import time
from pathlib import Path, PurePath, PurePosixPath

CHANGED = "changed"
UNTRACKED = "untracked"
ROWS_MOST = 1 << 14  # so a folder of many untracked files keeps the part bounded (A03)
STATUS_WORD = 3  # a status row's path starts past its two letters and a blank
# On Windows a rename over a file another program has open fails, as the part's read of
# the last reading may be at that moment: tried again for a second in all, longer than a
# read of a reading takes, rather than ending with nothing written.
REPLACE_TRIES = 50
REPLACE_PAUSE = 0.02  # seconds
# A git stopped past this, as one hung on a folder that stopped answering, so every reading
# ends, written, and the part, which starts another when one never comes, never gathers
# readings that run on (A03).
GIT_SECONDS = 60


def git(top: str, *words: str, ok: tuple[int, ...] = (0,)) -> str:
    try:
        done = subprocess.run(["git", "--no-optional-locks", "-C", top, *words],
                              capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=GIT_SECONDS)
    except subprocess.TimeoutExpired:
        raise RuntimeError(f"git {words[0]} ran past {GIT_SECONDS} s, so it was stopped") \
            from None
    if done.returncode not in ok:
        raise RuntimeError(done.stderr.strip() or f"git {words[0]} ended with {done.returncode}")
    return done.stdout


def top_of(folder: str) -> str | None:
    """The top of the repository holding the folder, named from it; none outside one."""
    done = subprocess.run(["git", "-C", folder, "rev-parse", "--show-cdup"],
                          capture_output=True, text=True, timeout=GIT_SECONDS)
    return os.path.normpath(os.path.join(folder, done.stdout.strip())) \
        if done.returncode == 0 else None


def held(top: str) -> list[str]:
    """The newest commits a remote holds of those HEAD comes from, where HEAD comes from
    a commit no remote holds; none where a remote holds HEAD, or none of its commits, as
    in a repository never pushed, or there is no commit yet."""
    if not git(top, "rev-parse", "--verify", "--quiet", "HEAD", ok=(0, 1)) or \
            not git(top, "for-each-ref", "--count=1", "refs/remotes"):
        return []
    boundary = [row[1:] for row in git(top, "rev-list", "--boundary", "HEAD", "--not",
                                       "--remotes").splitlines() if row.startswith("-")]
    return git(top, "merge-base", "--independent", *boundary).split() \
        if len(boundary) > 1 else boundary


def names(listed: str) -> set[str]:
    return set(filter(None, listed.split("\0")))


def committed(top: str) -> set[str]:
    """The files the commits no remote holds changed. Past a merge of two lines a remote
    holds apart, a file counts where it differs from both."""
    changed: set[str] | None = None
    for base in held(top):
        differ = names(git(top, "diff", "--name-only", "-z", "--no-renames", base, "HEAD",
                           "--"))
        changed = differ if changed is None else changed & differ
    return changed or set()


def marks(top: str) -> dict[PurePosixPath, str]:
    """Each file a remote lacks, by its path from the top, and each folder holding one."""
    changed, untracked = committed(top), set()
    for row in names(git(top, "status", "--porcelain", "-z", "--untracked-files=all",
                         "--no-renames")):
        (untracked if row.startswith("??") else changed).add(row[STATUS_WORD:])
    marked: dict[PurePosixPath, str] = {}
    for what, paths in ((UNTRACKED, untracked), (CHANGED, changed)):
        for path in paths:
            if not os.path.lexists(os.path.join(top, path)):
                continue
            for at in (PurePosixPath(path), *PurePosixPath(path).parents):
                if marked.get(at) in (what, CHANGED):
                    break  # and so is every folder above it
                marked[at] = what
    return marked


def rows(folders: list[str]) -> list[str]:
    """The rows of each repository holding a folder, the shallowest first, so a cut drops
    the deepest."""
    found: dict[str, str] = {}
    errors: list[str] = []
    for top in dict.fromkeys(top for top in map(top_of, folders) if top):
        try:
            for path, what in marks(top).items():
                whole = PurePath(top, path).as_posix()
                if found.get(whole) != CHANGED and "\n" not in whole:
                    found[whole] = what
        except RuntimeError as failed:
            errors.append(f"error {top}: {failed}".replace("\n", " "))
    ordered = sorted(found, key=lambda path: (path.count("/"), path))
    return errors + [f"{found[path]} {path}" for path in ordered]


def main() -> None:
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out, folders = Path(sys.argv[1]), sys.argv[2:]
    try:
        found = rows(folders)
    except (OSError, subprocess.TimeoutExpired) as failed:  # as git missing from the PATH, or hung
        found = [f"error {failed}"]
    # Named by this run, so two vulpens of one tree never write one file at once.
    temporary = out.with_name(f"{out.name}.{os.getpid()}")
    # Its rows end in \n on every system, as the part splits them there: Windows' text
    # mode would end each in \r\n, and no path would match.
    temporary.write_text("".join(f"{row}\n" for row in found[:ROWS_MOST]),
                         encoding="utf-8", newline="\n")
    for tried in range(1, REPLACE_TRIES + 1):
        try:
            temporary.replace(out)
            return
        except PermissionError:
            if tried == REPLACE_TRIES:
                raise
            time.sleep(REPLACE_PAUSE)


if __name__ == "__main__":
    main()
