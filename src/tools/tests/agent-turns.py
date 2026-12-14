#!/usr/bin/env python3
"""Fail when ai revert loses what changed beside a turn's lines (A00, A02).

The bridge, src/tools/claude/agent.py, keeps each turn of a conversation that changed
files as git trees, and ai revert takes the newest back. Here its functions run as the
part and Claude Code's hooks run them, on scratch git repositories in a temporary folder,
with no Claude: each case makes a repository, plays what turns and the person do to its
files, and checks the files and what the bridge said.

Usage: python3 src/tools/tests/agent-turns.py
"""
import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

AGENT = Path(__file__).resolve().parents[1] / "claude" / "agent.py"
LINES = 12  # of each scratch file, so two turns' changes fit apart


def bridge():
    """agent.py as a module, as its hooks import nothing else."""
    spec = importlib.util.spec_from_file_location("agent", AGENT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


agent = bridge()


def git(top: Path, *arguments: str) -> str:
    return subprocess.run(["git", "-C", str(top), *arguments], capture_output=True,
                          text=True, check=True).stdout


def numbered(name: str, changed: dict[int, str] | None = None) -> str:
    """A scratch file's text: a line per number, some changed."""
    return "".join(f"{(changed or {}).get(at, f'{name} line {at}')}\n"
                   for at in range(1, LINES + 1))


class Scratch:
    """A git repository of two files committed, and the folder beside it where the
    bridge keeps conversations, as a run's mailbox's parent."""

    def __init__(self, folder: Path):
        self.top = folder / "tree"
        self.top.mkdir()
        git(self.top, "init", "-q")
        for name in ("a.txt", "b.txt"):
            self.write(name, numbered(name))
        git(self.top, "add", "-A")
        git(self.top, "-c", "user.name=test", "-c", "user.email=test@test.invalid",
            "commit", "-q", "-m", "start")
        self.chats = folder / "agent"
        self.box = self.chats / "run"
        (self.box / ".vulpen").mkdir(parents=True)
        self.top = Path(git(self.top, "rev-parse", "--show-toplevel").strip())

    def write(self, name: str, text: str) -> None:
        Path(self.top, name).write_text(text, encoding="utf-8")

    def read(self, name: str) -> str | None:
        path = Path(self.top, name)
        return path.read_text(encoding="utf-8") if path.exists() else None

    def kept_turn(self, number: str, change) -> None:
        """A turn of the conversation that changed files as change does, kept as a row of
        its N.turns, as a turn's end keeps it."""
        before = agent.snapshot(str(self.top))
        change()
        after = agent.snapshot(str(self.top))
        with open(self.chats / f"{number}.turns", "a", encoding="utf-8") as turns:
            turns.write(f"{before[1]}\t{after[1]}\t{before[0]}\n")


def expect(what: str, got, wanted) -> None:
    if got != wanted:
        sys.exit(f"FAIL {what}:\n  got    {got!r}\n  wanted {wanted!r}")


def revert_merges(scratch: Scratch) -> None:
    """A turn changed lines 2 and 3 of a.txt and added c.txt; the person then changed
    line 9 of a.txt. Revert takes the turn's lines back and keeps the person's."""
    def turn():
        scratch.write("a.txt", numbered("a.txt", {2: "turn 2", 3: "turn 3"}))
        scratch.write("c.txt", "new\n")
    scratch.kept_turn("1", turn)
    scratch.write("a.txt", numbered("a.txt", {2: "turn 2", 3: "turn 3", 9: "person 9"}))
    said = agent.taken_back(scratch.chats, "1")
    expect("revert's step", said, "· took back #1's turn: a.txt, c.txt")
    expect("a.txt after revert", scratch.read("a.txt"), numbered("a.txt", {9: "person 9"}))
    expect("c.txt after revert", scratch.read("c.txt"), None)
    expect("the row marked", (scratch.chats / "1.turns").read_text().startswith("taken\t"),
           True)


def revert_refused_on_conflict(scratch: Scratch) -> None:
    """The person changed a line the turn changed: revert writes nothing, naming the
    file, though b.txt alone would have merged."""
    def turn():
        scratch.write("a.txt", numbered("a.txt", {3: "turn 3"}))
        scratch.write("b.txt", numbered("b.txt", {5: "turn 5"}))
    scratch.kept_turn("1", turn)
    scratch.write("a.txt", numbered("a.txt", {3: "person 3"}))
    said = agent.taken_back(scratch.chats, "1")
    expect("revert's refusal", said, "· did not take back #1's turn: a.txt changed since "
           "where it changed them; take those back by hand, or ask claude")
    expect("a.txt kept", scratch.read("a.txt"), numbered("a.txt", {3: "person 3"}))
    expect("b.txt kept", scratch.read("b.txt"), numbered("b.txt", {5: "turn 5"}))


def revert_added_and_deleted(scratch: Scratch) -> None:
    """A file the turn added goes only as the turn left it; one it deleted comes back
    only while absent."""
    def turn():
        scratch.write("c.txt", "new\n")
        Path(scratch.top, "b.txt").unlink()
    scratch.kept_turn("1", turn)
    scratch.write("c.txt", "new\nperson\n")
    said = agent.taken_back(scratch.chats, "1")
    expect("an added file changed since", said, "· did not take back #1's turn: c.txt "
           "changed since where it changed them; take those back by hand, or ask claude")
    expect("b.txt not back while refused", scratch.read("b.txt"), None)
    scratch.write("c.txt", "new\n")
    expect("taken back", agent.taken_back(scratch.chats, "1"),
           "· took back #1's turn: b.txt, c.txt")
    expect("b.txt back", scratch.read("b.txt"), numbered("b.txt"))
    expect("c.txt gone", scratch.read("c.txt"), None)


CASES = [revert_merges, revert_refused_on_conflict, revert_added_and_deleted]


def main() -> None:
    # The person's own git settings, as signing or hooks, stay out of the scratch runs.
    os.environ["GIT_CONFIG_GLOBAL"] = os.devnull
    os.environ["GIT_CONFIG_NOSYSTEM"] = "1"
    for case in CASES:
        with tempfile.TemporaryDirectory() as folder:
            case(Scratch(Path(folder)))
        print(f"ok {case.__name__}")


if __name__ == "__main__":
    main()
