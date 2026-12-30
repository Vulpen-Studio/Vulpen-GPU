#!/usr/bin/env python3
"""What git says of the files a remote lacks, in the repositories holding some folders,
and what the last commit holds of the files open in an editor.

  git-status.py OUT OPEN FOLDER...

What the git-status part starts every few seconds, for the tree, the graph and the editors
to mark.
Writes OUT whole, which the part waits for: a row a file or a folder, by its absolute
path from the FOLDER as given, joined by /: `changed PATH` for a file edited or staged
since the last commit, or changed by a commit no remote holds; `untracked PATH` for one
git tracks not, ignored ones aside; and the same for each folder holding either, up to
the repository's top, changed over untracked. A file gone has no row. A FOLDER in no
repository adds none; a git that fails, or runs past a minute, adds `error TEXT`.

OPEN holds a row a file open in an editor, `BLOB PATH`: the blob the part holds of it, or
- for none. Each that a repository holds, or would take, adds `committed BLOB SIZE PATH`,
where BLOB is git's name of what the last commit holds of it, or `new` where it holds none
yet, and SIZE is how many bytes of that follow the row, a break after them; - where the
part holds that blob, as while nobody commits, so a reading costs no more for a large file.
One git ignores, a link, one in no repository and one past TEXT_MOST add none.
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path, PurePath, PurePosixPath

from apart import GIT_SECONDS, git, git_bytes, written

CHANGED = "changed"
UNTRACKED = "untracked"
ROWS_MOST = 1 << 14  # so a folder of many untracked files keeps the part bounded (A03)
STATUS_WORD = 3  # a status row's path starts past its two letters and a blank
NEW = "new"  # in a blob's place, of a file the last commit does not hold
TEXT_MOST = 1 << 20  # bytes of a file handed on, so the editor compares it as typed (C03)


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


def unpushed(top: str) -> set[str]:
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
    changed, untracked = unpushed(top), set()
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


def holding(path: str) -> str | None:
    """The top of the repository a file is in, nearest first, as one lies in another; none
    outside one. Looked for on the disk, as a git a file would cost more than the rest."""
    for folder in PurePath(path).parents:
        if os.path.lexists(folder / ".git"):
            return str(folder)
    return None


def blobs(top: str, names: list[str]) -> dict[str, tuple[str, int]]:
    """What the last commit holds of each file, by its path from the top: its blob and how
    many bytes that is; NEW and none of a file git would take, or that is staged alone."""
    found: dict[str, tuple[str, int]] = {}
    for row in git(top, "ls-tree", "-z", "-l", "HEAD", "--", *names,
                   ok=(0, 128)).split("\0"):  # 128 as with no commit yet
        what, _, name = row.partition("\t")
        if name and what.split()[1] == "blob":
            found[name] = what.split()[2], int(what.split()[3])
    if lacking := [name for name in names if name not in found]:
        for name in filter(None, git(top, "--literal-pathspecs", "ls-files", "-z", "--cached",
                                     "--others", "--exclude-standard", "--", *lacking,
                                     ok=(0, 128)).split("\0")):
            found.setdefault(name, (NEW, 0))
    return found


def committed(opened: str) -> str:
    """The rows of the files OPEN names, each with what the last commit holds of it where
    the part holds another blob."""
    held = {path: blob for blob, _, path in
            (row.partition(" ") for row in opened.splitlines()) if path}
    inside: dict[str, dict[str, str]] = {}
    for path in held:
        if not os.path.islink(path) and (top := holding(path)):
            inside.setdefault(top, {})[PurePath(os.path.relpath(path, top)).as_posix()] = path
    said: list[str] = []
    for top, paths in inside.items():
        found = {paths[name]: blob for name, blob in blobs(top, list(paths)).items()
                 if name in paths and blob[1] <= TEXT_MOST}
        for path, (blob, size) in found.items():
            if held[path] == blob:
                said.append(f"committed {blob} - {path}\n")
            else:
                text = b"" if blob == NEW else git_bytes(top, "cat-file", "blob", blob)
                said.append(f"committed {blob} {size} {path}\n"
                            f"{text.decode('utf-8', 'surrogateescape')}\n")
    return "".join(said)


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
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    out, opened, folders = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:]
    try:
        found = rows(folders)
    except (OSError, subprocess.TimeoutExpired) as failed:  # as git missing from the PATH, or hung
        found = [f"error {failed}"]
    texts = ""
    try:
        texts = committed(opened.read_text(encoding="utf-8"))
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as failed:
        found.insert(0, f"error {failed}".replace("\n", " "))
    written(out, "".join(f"{row}\n" for row in found[:ROWS_MOST]) + texts)


if __name__ == "__main__":
    main()
