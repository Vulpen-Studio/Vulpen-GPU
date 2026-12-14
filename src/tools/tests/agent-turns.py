#!/usr/bin/env python3
"""Fail when ai revert loses what changed beside a turn's lines, or a conversation's
history holds another's (A00, A02).

The bridge, src/tools/claude/agent.py, keeps each turn of a conversation that changed
files as git trees and as commits on a ref of the conversation's own, and ai revert takes
the newest back. Here its functions run as the part and Claude Code's hooks run them, on
scratch git repositories in a temporary folder, with no Claude: each case makes a
repository, plays what turns and the person do to its files, and checks the files, the
history and what the bridge said.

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

    def kept_turn(self, number: str, change, words: str = "change them") -> str:
        """A turn of the conversation that changed files as change does, its own tools
        writing each, kept as a turn's end keeps it; the step it ends with."""
        before = agent.snapshot(str(self.top))
        change()
        after = agent.snapshot(str(self.top))
        own = git(self.top, "diff", "--name-only", before[1], after[1]).split()
        return agent.kept_changes(self.box, number, before, after, own, words)

    def history(self, number: str, format: str = "%s") -> list[str]:
        ref = agent.history(self.chats, number)
        if not git(self.top, "for-each-ref", ref).strip():
            return []
        return git(self.top, "log", f"--format={format}", ref).splitlines()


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


def history_chain(scratch: Scratch) -> None:
    """Each turn is two commits on its conversation's ref, the tree as it found it and
    its own changes; the person's save between turns is in the second's base, not in a
    turn; a revert adds its own; no branch moves."""
    branch = git(scratch.top, "rev-parse", "HEAD")
    step = scratch.kept_turn("1", lambda: scratch.write("a.txt", numbered("a.txt", {2: "x"})),
                             "tidy a.txt\nand more words")
    ref = agent.history(scratch.chats, "1")
    expect("the step names the history", step.endswith(f"; git log {ref} holds its history\n"),
           True)
    scratch.write("b.txt", numbered("b.txt", {7: "person 7"}))
    scratch.kept_turn("1", lambda: scratch.write("a.txt", numbered("a.txt", {2: "x", 4: "y"})),
                      "now line 4")
    agent.taken_back(scratch.chats, "1")
    expect("the history", scratch.history("1"), [
        "#1's turn taken back", "#1: now line 4", "as #1's turn found it", "#1: tidy a.txt",
        "as #1's turn found it"])
    expect("who kept it", set(scratch.history("1", "%an <%ae>|%cn <%ce>")),
           {"Vulpen ai #1 <ai@vulpen.invalid>|Vulpen ai #1 <ai@vulpen.invalid>"})
    expect("a turn's commit holds its change alone",
           git(scratch.top, "diff", "--name-only", f"{ref}~1~1", f"{ref}~1").split(), ["a.txt"])
    expect("the person's save is in the base",
           git(scratch.top, "diff", "--name-only", f"{ref}~3", f"{ref}~2").split(),
           ["b.txt"])
    expect("the files as the history's tip", git(scratch.top, "show", f"{ref}:a.txt"),
           numbered("a.txt", {2: "x"}))
    expect("no branch moved", git(scratch.top, "rev-parse", "HEAD"), branch)
    expect("the row holds the commit",
           (scratch.chats / "1.turns").read_text().splitlines()[1].split("\t")[3],
           git(scratch.top, "rev-parse", f"{ref}~1").strip())


def old_rows_read(scratch: Scratch) -> None:
    """A row kept before turns had commits, three fields, still takes back, and a
    revert that finds a file changed since keeps that as a commit of its own first."""
    before = agent.snapshot(str(scratch.top))
    scratch.write("a.txt", numbered("a.txt", {2: "old"}))
    after = agent.snapshot(str(scratch.top))
    (scratch.chats / "1.turns").write_text(f"{before[1]}\t{after[1]}\t{before[0]}\n")
    scratch.kept_turn("1", lambda: scratch.write("b.txt", numbered("b.txt", {2: "new"})))
    scratch.write("b.txt", numbered("b.txt", {2: "new", 9: "person"}))
    expect("the newer", agent.taken_back(scratch.chats, "1"), "· took back #1's turn: b.txt")
    expect("the older", agent.taken_back(scratch.chats, "1"), "· took back #1's turn: a.txt")
    expect("both files", (scratch.read("a.txt"), scratch.read("b.txt")),
           (numbered("a.txt"), numbered("b.txt", {9: "person"})))
    expect("the history", scratch.history("1"), [
        "#1's turn taken back", "#1's turn taken back", "as taking back #1's turn found it",
        "#1: change them", "as #1's turn found it"])


def reused_number_pruned(scratch: Scratch) -> None:
    """A number whose N.turns went loses its history: at the next turn kept under it,
    and at a usage fetch for every number."""
    for number in ("2", "3"):
        scratch.kept_turn(number, lambda: scratch.write("a.txt", numbered("a.txt", {5: number})))
        (scratch.chats / f"{number}.turns").unlink()  # as ai remove does
    scratch.kept_turn("2", lambda: scratch.write("b.txt", numbered("b.txt", {5: "again"})),
                      "the new #2")
    expect("the new #2's history alone", scratch.history("2"),
           ["#2: the new #2", "as #2's turn found it"])
    (scratch.box / ".about").write_text(f"folder {scratch.top}\nsince 0\nbeat 0\n")
    agent.status(scratch.box, "")
    expect("#3's history pruned", scratch.history("3"), [])
    expect("#2's history kept", len(scratch.history("2")), 2)


CASES = [revert_merges, revert_refused_on_conflict, revert_added_and_deleted, history_chain,
         old_rows_read, reused_number_pruned]


def main() -> None:
    # The person's own git settings, as signing or hooks, stay out of the scratch runs.
    os.environ["GIT_CONFIG_GLOBAL"] = os.devnull
    os.environ["GIT_CONFIG_NOSYSTEM"] = "1"
    os.environ[agent.PROGRAM_SET] = ""  # no usage fetch asks the person's Claude Code
    for case in CASES:
        with tempfile.TemporaryDirectory() as folder:
            case(Scratch(Path(folder)))
        print(f"ok {case.__name__}")


if __name__ == "__main__":
    main()
