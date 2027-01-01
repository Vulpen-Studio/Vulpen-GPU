#!/usr/bin/env python3
"""Fail when two conversations' turns in one tree write over each other's lines, when
ai revert loses what changed beside a turn's lines, when a conversation's history holds
another's, when a turn may change what its conversation runs through, or when Claude
Code starts in a folder whose own settings or skills run or allow something before the
person said yes to them (A00, A01, A02, A07).

The bridge, src/tools/claude/agent.py, lets the lines a running turn changed be its own
until it ends: another turn's edit of them waits and is refused, a Bash line's change of
them is put back. It keeps each turn of a conversation that changed files as git trees
and as commits on a ref of the conversation's own, and ai revert takes the newest back.
Here its functions run as the part and Claude Code's hooks run them, on scratch git
repositories in a temporary folder, with no Claude: each case makes a repository, plays
what turns and the person do to its files, and checks the files, the history and what
the bridge said.

Usage: python3 src/tools/tests/agent-turns.py
"""
import contextlib
import importlib.util
import io
import json
import os
import subprocess
import sys
import tempfile
import threading
import time
from datetime import datetime, timedelta, timezone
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
SAVES_WAIT = agent.SAVES_WAIT_SECONDS  # as a run's part answers the saves line within it


def git(top: Path, *arguments: str) -> str:
    return subprocess.run(["git", "-C", str(top), *arguments], capture_output=True,
                          text=True, check=True).stdout


def numbered(name: str, changed: dict[int, str] | None = None) -> str:
    """A scratch file's text: a line per number, some changed."""
    return "".join(f"{(changed or {}).get(at, f'{name} line {at}')}\n"
                   for at in range(1, LINES + 1))


def rule_root(path: Path) -> str:
    """A folder as Claude Code's permission rules name it from the root: //home/x, and
    //c/Users/x for C:\\Users\\x, as it matches Windows paths in POSIX form."""
    posix = path.resolve().as_posix()
    if posix[1:3] == ":/":
        posix = f"/{posix[0].lower()}{posix[2:]}"
    return f"/{posix}"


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
        """In LF lines on every system, or in CRLF where the file holds CRLF now, as
        Claude Code keeps a file's line ends."""
        path = Path(self.top, name)
        crlf = path.exists() and b"\r\n" in path.read_bytes()
        path.write_text(text, encoding="utf-8", newline="\r\n" if crlf else "\n")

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


class Turn:
    """A turn running in the scratch run: its record of lines begun as the bridge begins
    it, its edits and Bash lines through the hooks Claude Code runs around them."""

    def __init__(self, scratch: Scratch, chat: str):
        self.scratch, self.chat, self.name = scratch, chat, f"turn{chat}"
        self.before = agent.snapshot(str(scratch.top))
        agent.began_owning(scratch.box, self.name, chat, self.before[0])
        (scratch.box / f"{self.name}.told").write_text("")  # removed as the turn ends

    def hook(self, function, payload: dict, *arguments) -> str:
        """A hook as Claude Code runs it, its payload on standard input: what it
        printed."""
        sys.stdin, printed = io.StringIO(json.dumps(payload)), io.StringIO()
        try:
            with contextlib.redirect_stdout(printed):
                function(self.scratch.box, self.name, *arguments)
        finally:
            sys.stdin = sys.__stdin__
        return printed.getvalue()

    def edit(self, name: str, old: str, new: str) -> str:
        """An Edit: the guard, then where it lets it go, the edit as Claude Code makes
        it and the hook after it; why the guard refused it, else nothing."""
        payload = {"tool_name": "Edit", "tool_input": {
            "file_path": str(Path(self.scratch.top, name)), "old_string": old,
            "new_string": new}}
        refused = self.hook(agent.guard, payload, self.chat, str(self.scratch.top))
        if refused:
            return json.loads(refused)["hookSpecificOutput"]["permissionDecisionReason"]
        self.scratch.write(name, self.scratch.read(name).replace(old, new, 1))
        self.hook(agent.wrote, payload)
        return ""

    def bash(self, change) -> str:
        """A Bash line that changes files as change does, between the hooks: what Claude
        is told after it."""
        self.hook(agent.bash_watch, {}, str(self.scratch.top), "before")
        change()
        said = self.hook(agent.bash_watch, {}, str(self.scratch.top), "after")
        return json.loads(said)["hookSpecificOutput"]["additionalContext"] if said else ""

    def end(self, words: str = "change them") -> str:
        """The turn's end, as the bridge's: the step naming what it changed."""
        (self.scratch.box / f"{self.name}.told").unlink()
        return agent.turn_end(self.scratch.box, self.name, {
            "start": str(self.scratch.top), "chat": self.chat, "words": words}, self.before)


def kept(scratch: Scratch, chat: str) -> list[str]:
    """The files the conversation's newest kept turn changed; none where it kept none."""
    ref = agent.history(scratch.chats, chat)
    if not git(scratch.top, "for-each-ref", ref).strip():
        return []
    return git(scratch.top, "show", "--name-only", "--format=", ref).split()


class Person:
    """The person saving files in Vulpen's editor while turns run, and the part answering
    the bridge's saves with them, as the text part's saves line names them, from a
    thread, as the part answers at its next look."""

    def __init__(self, scratch: Scratch):
        self.scratch, self.rows, self.done = scratch, [], threading.Event()
        (scratch.box / ".about").write_text(f"folder {scratch.top}\nsince 0\nbeat 0\n")

    def __enter__(self) -> "Person":
        agent.SAVES_WAIT_SECONDS = SAVES_WAIT
        threading.Thread(target=self.answer, daemon=True).start()
        return self

    def __exit__(self, *_) -> None:
        self.done.set()
        agent.SAVES_WAIT_SECONDS = 0

    def save(self, name: str, text: str, ago: float = 0) -> None:
        """The file saved, ago seconds before now as its row names it."""
        self.scratch.write(name, text)
        at = datetime.now(timezone.utc) - timedelta(seconds=ago)
        self.rows.append(f"{name}, saved at {at.strftime(agent.SAVED_AT)[:-3]}Z")

    def answer(self) -> None:
        while not self.done.wait(0.01):
            for asked in (self.scratch.box / ".vulpen").glob("*.saves"):
                reply = self.scratch.box / ".agent" / f"{asked.stem}.saved"
                reply.parent.mkdir(exist_ok=True)
                part = reply.with_name(f"{reply.name}.part")
                part.write_text("".join(f"{row}\n" for row in self.rows), encoding="utf-8")
                os.replace(part, reply)
                asked.unlink()


def files_of(scratch: Scratch, chat: str) -> list[str]:
    """The files the conversation's newest kept turn changed, as its commit holds them."""
    return git(scratch.top, "show", "--name-only", "--format=",
               agent.history(scratch.chats, chat)).split()


def said(scratch: Scratch) -> list[str]:
    """The rows the bridge posted for the terminal since asked last, its turn left off."""
    rows = []
    for post in sorted((scratch.box / ".vulpen").glob("*.say")):
        rows += post.read_text(encoding="utf-8").splitlines()[1:]
        post.unlink()
    return rows


def a_txt(changed: dict[int, str]) -> str:
    return numbered("a.txt", changed)


def line(number: int, text: str = "") -> str:
    """Line number of a.txt as numbered writes it, its end too, so an edit names it whole."""
    return f"{text or f'a.txt line {number}'}\n"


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
    said = agent.taken_back(scratch.box, "1")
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
    said = agent.taken_back(scratch.box, "1")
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
    said = agent.taken_back(scratch.box, "1")
    expect("an added file changed since", said, "· did not take back #1's turn: c.txt "
           "changed since where it changed them; take those back by hand, or ask claude")
    expect("b.txt not back while refused", scratch.read("b.txt"), None)
    scratch.write("c.txt", "new\n")
    expect("taken back", agent.taken_back(scratch.box, "1"),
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
    agent.taken_back(scratch.box, "1")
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


def edit_within_a_second(scratch: Scratch) -> None:
    """A snapshot holds an edit as long as what it replaced, made in the second git last
    wrote its index, which git finds by the index's time alone."""
    at = time.time() // 1 - 60

    def write(text: str) -> None:
        scratch.write("a.txt", text)
        os.utime(scratch.top / "a.txt", (at, at))
    write(numbered("a.txt"))
    git(scratch.top, "add", "-A")
    os.utime(scratch.top / ".git" / "index", (at, at))
    _, before = agent.snapshot(str(scratch.top))
    write(numbered("a.txt", {1: "the person's"}))
    _, after = agent.snapshot(str(scratch.top))
    expect("the edit seen", git(scratch.top, "diff", "--name-only", before, after), "a.txt\n")


def old_rows_read(scratch: Scratch) -> None:
    """A row kept before turns had commits, three fields, still takes back, and a
    revert that finds a file changed since keeps that as a commit of its own first."""
    before = agent.snapshot(str(scratch.top))
    scratch.write("a.txt", numbered("a.txt", {2: "old"}))
    after = agent.snapshot(str(scratch.top))
    (scratch.chats / "1.turns").write_text(f"{before[1]}\t{after[1]}\t{before[0]}\n")
    scratch.kept_turn("1", lambda: scratch.write("b.txt", numbered("b.txt", {2: "new"})))
    scratch.write("b.txt", numbered("b.txt", {2: "new", 9: "person"}))
    expect("the newer", agent.taken_back(scratch.box, "1"), "· took back #1's turn: b.txt")
    expect("the older", agent.taken_back(scratch.box, "1"), "· took back #1's turn: a.txt")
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


def different_lines_both_go(scratch: Scratch) -> None:
    """Two turns change different lines of one file, each twice and in turn: every edit
    goes at once, and each turn's commit holds its own lines alone."""
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    for turn, number in ((one, 2), (two, 10), (one, 4), (two, 11)):
        expect(f"#{turn.chat}'s edit of line {number}",
               turn.edit("a.txt", line(number), line(number, f"#{turn.chat} {number}")), "")
    expect("no waits", said(scratch), [])
    expect("a.txt", scratch.read("a.txt"),
           a_txt({2: "#1 2", 4: "#1 4", 10: "#2 10", 11: "#2 11"}))
    one.end(), two.end()
    for chat, changed in (("1", {2: "#1 2", 4: "#1 4"}), ("2", {10: "#2 10", 11: "#2 11"})):
        expect(f"#{chat}'s commit", git(scratch.top, "show",
                                        f"{agent.history(scratch.chats, chat)}:a.txt"),
               a_txt(changed))


def same_lines_wait_then_refused(scratch: Scratch) -> None:
    """A turn's edit of lines another running turn changed waits, says so once, and is
    refused, naming the turn, the file and the lines; the file keeps the first's."""
    agent.EDIT_WAIT_SECONDS = 1
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    one.edit("a.txt", line(3) + line(4), "#1 3\n#1 4\n")
    began = time.monotonic()
    refused = two.edit("a.txt", "#1 4\n", "#2 4\n")
    expect("waited", time.monotonic() - began >= 1, True)
    expect("the refusal", refused, "#1, a turn of this Vulpen that still runs after 0 min, "
           "changed line 4 of a.txt, which this edit changes too: leave those lines to #1, "
           "or tell the person, who can stop it")
    expect("the wait's step", said(scratch), ["· waits for #1, which changed line 4 of a.txt"])
    expect("a.txt", scratch.read("a.txt"), a_txt({3: "#1 3", 4: "#1 4"}))
    expect("an insertion inside the run waits too",
           two.edit("a.txt", "#1 3\n#1 4\n", "#1 3\n#2 new\n#1 4\n") != "", True)
    expect("next to it goes", two.edit("a.txt", line(5), line(5, "#2 5")), "")


def crlf_lines_wait(scratch: Scratch) -> None:
    """In a file of CRLF lines, as a Windows checkout holds, an edit of lines another
    running turn changed waits and is refused all the same, though Claude gives its old
    text in LF lines, as Claude Code matches it by the file's lines."""
    agent.EDIT_WAIT_SECONDS = 1
    Path(scratch.top, "a.txt").write_bytes(numbered("a.txt").replace("\n", "\r\n").encode())
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    one.edit("a.txt", line(3) + line(4), "#1 3\n#1 4\n")
    expect("CRLF kept", b"#1 3\r\n#1 4\r\n" in Path(scratch.top, "a.txt").read_bytes(), True)
    began = time.monotonic()
    refused = two.edit("a.txt", "#1 3\n#1 4\n", "#1 3\n#2 4\n")
    expect("waited", time.monotonic() - began >= 1, True)
    expect("the refusal", refused, "#1, a turn of this Vulpen that still runs after 0 min, "
           "changed line 4 of a.txt, which this edit changes too: leave those lines to #1, "
           "or tell the person, who can stop it")
    expect("a.txt", scratch.read("a.txt"), a_txt({3: "#1 3", 4: "#1 4"}))
    expect("next to it goes", two.edit("a.txt", line(5), line(5, "#2 5")), "")


def bash_puts_back(scratch: Scratch) -> None:
    """A Bash line changing a running turn's line and another: the first comes back as
    that turn left it, the other stays, and Claude and the person are told."""
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    one.edit("a.txt", line(3), line(3, "#1 3"))
    told = two.bash(lambda: scratch.write("a.txt", a_txt({3: "sed 3", 10: "sed 10"})))
    expect("a.txt", scratch.read("a.txt"), a_txt({3: "#1 3", 10: "sed 10"}))
    expect("Claude is told", told, "Vulpen put back #1's line 3 of a.txt: this command "
           "changed them, and #1 is a turn that still runs beside this one. The command's "
           "other changes stay. Leave those lines to #1, or ask the person.")
    expect("the person is told", said(scratch), [
        "· put back #1's line 3 of a.txt, which this line changed; its other changes stay"])
    expect("#2's own lines go on", one.edit("a.txt", line(10, "sed 10"), "x\n") != "", True)


def stale_whole_file(scratch: Scratch) -> None:
    """A Bash line writing a whole file from an old read, as cat > does, would drop the
    lines a running turn added since: they come back, and the line's own change stays,
    which alone is the writing turn's."""
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    one.edit("a.txt", line(6), line(6) + "#1 added\n#1 added too\n")
    two.bash(lambda: scratch.write("a.txt", a_txt({12: "#2 12"})))
    expect("a.txt", scratch.read("a.txt"), a_txt({6: "a.txt line 6\n#1 added\n#1 added too",
                                                   12: "#2 12"}))
    two.end("write a.txt")
    expect("#2's commit", git(scratch.top, "show",
                              f"{agent.history(scratch.chats, '2')}:a.txt"), a_txt({12: "#2 12"}))


def save_while_asked(scratch: Scratch) -> None:
    """The person's save while they decide on a Bash line is theirs: the line's window
    opens as they allow it, so the turn keeps, and revert takes back, the line's own."""
    one = Turn(scratch, "1")
    one.hook(agent.bash_watch, {}, str(scratch.top), "before")
    scratch.write("b.txt", numbered("b.txt", {4: "person 4"}))
    agent.bash_answered(scratch.box, one.name, str(scratch.top), True)
    scratch.write("a.txt", a_txt({3: "sed 3"}))
    one.hook(agent.bash_watch, {}, str(scratch.top), "after")
    one.end("sed a.txt")
    expect("the turn keeps", kept(scratch, "1"), ["a.txt"])


def refused_line_takes_nothing(scratch: Scratch) -> None:
    """A Bash line the person refused never ran: what they save after it, till the
    turn's end, is no turn's."""
    one = Turn(scratch, "1")
    one.hook(agent.bash_watch, {}, str(scratch.top), "before")
    agent.bash_answered(scratch.box, one.name, str(scratch.top), False)
    scratch.write("b.txt", numbered("b.txt", {4: "person 4"}))
    one.end("sed a.txt")
    expect("the turn keeps", kept(scratch, "1"), [])


def failed_line_ends(scratch: Scratch) -> None:
    """A Bash line that failed ends as one that ran: what the person saves after it is
    no turn's."""
    one = Turn(scratch, "1")
    one.hook(agent.bash_watch, {}, str(scratch.top), "before")
    scratch.write("a.txt", a_txt({3: "sed 3"}))
    one.hook(agent.bash_watch, {}, str(scratch.top), "failed")
    scratch.write("b.txt", numbered("b.txt", {4: "person 4"}))
    one.end("sed a.txt")
    expect("the turn keeps", kept(scratch, "1"), ["a.txt"])


def unclosed_line_takes_nothing(scratch: Scratch) -> None:
    """A Bash line no hook closed, as one a rule refused: the next line's window opens
    anew, so the person's save between them is no turn's."""
    one = Turn(scratch, "1")
    one.hook(agent.bash_watch, {}, str(scratch.top), "before")
    scratch.write("b.txt", numbered("b.txt", {4: "person 4"}))
    one.bash(lambda: scratch.write("a.txt", a_txt({3: "sed 3"})))
    one.end("sed a.txt")
    expect("the turn keeps", kept(scratch, "1"), ["a.txt"])


def edit_while_line_runs(scratch: Scratch) -> None:
    """Another turn's edit while a Bash line runs stays that turn's: its next edit of
    the same line goes, and the line's turn keeps only what the line changed."""
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    two.bash(lambda: (one.edit("a.txt", line(3), line(3, "#1 3")),
                      scratch.write("b.txt", numbered("b.txt", {4: "sed 4"}))))
    expect("#1 edits its line again", one.edit("a.txt", line(3, "#1 3"), line(3, "#1 3!")),
           "")
    two.end("sed b.txt")
    expect("#2 keeps", kept(scratch, "2"), ["b.txt"])


def save_while_line_runs(scratch: Scratch) -> None:
    """The person's saves in Vulpen's editor while a turn's Bash line runs stay theirs,
    one the line wrote again after the save too: the turn keeps, and revert takes back,
    the line's other change alone."""
    with Person(scratch) as person:
        one = Turn(scratch, "1")
        one.bash(lambda: (scratch.write("a.txt", a_txt({3: "sed 3"})),
                          person.save("b.txt", numbered("b.txt", {4: "person 4"})),
                          person.save("c.txt", "person's\n"),
                          scratch.write("c.txt", "person's\nand the line's\n")))
        one.end("sed a.txt")
    expect("#1's commit", files_of(scratch, "1"), ["a.txt"])
    expect("taken back", agent.taken_back(scratch.box, "1"), "· took back #1's turn: a.txt")
    expect("the person's saves", (scratch.read("b.txt"), scratch.read("c.txt")),
           (numbered("b.txt", {4: "person 4"}), "person's\nand the line's\n"))


def save_before_line_counts(scratch: Scratch) -> None:
    """A file the person saved before a Bash line began is the line's to change: the
    turn keeps it."""
    with Person(scratch) as person:
        person.save("b.txt", numbered("b.txt", {4: "person 4"}), ago=60)
        one = Turn(scratch, "1")
        one.bash(lambda: scratch.write("b.txt", numbered("b.txt", {4: "person 4", 9: "sed 9"})))
        one.end("sed b.txt")
    expect("#1's commit", files_of(scratch, "1"), ["b.txt"])


TANGLED = ("· could not tell #1's lines of a.txt from lines another changed at or beside "
           "them, so `ai #1 revert` leaves those as they are\n")


def adjacent_lines_kept_apart(scratch: Scratch) -> None:
    """Two turns change lines next to each other, which git merges only as a clash: the
    first keeps its lines that stand apart, says it leaves the one beside the other's,
    and its revert takes back its own alone."""
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    one.edit("a.txt", line(3), line(3, "#1 3"))
    one.edit("a.txt", line(10), line(10, "#1 10"))
    two.edit("a.txt", line(4), line(4, "#2 4"))
    one.edit("a.txt", line(8), line(8, "#1 8"))
    expect("#1 says so", one.end().endswith(TANGLED), True)
    expect("#1's commit", git(scratch.top, "show", f"{agent.history(scratch.chats, '1')}:a.txt"),
           a_txt({8: "#1 8", 10: "#1 10"}))
    two.end()
    expect("taken back", agent.taken_back(scratch.box, "1"), "· took back #1's turn: a.txt")
    expect("a.txt", scratch.read("a.txt"), a_txt({3: "#1 3", 4: "#2 4"}))


def adjacent_to_person_kept(scratch: Scratch) -> None:
    """The person changes a line next to one a turn then changes: the turn's record holds
    neither, so its revert never takes back the person's line, and it says so."""
    one = Turn(scratch, "1")
    scratch.write("a.txt", a_txt({4: "person 4"}))
    one.edit("a.txt", line(3), line(3, "#1 3"))
    expect("#1 says so", one.end(), TANGLED)
    expect("nothing to take back", agent.taken_back(scratch.box, "1"),
           "· #1 has no turn that changed files left to take back")
    expect("a.txt", scratch.read("a.txt"), a_txt({3: "#1 3", 4: "person 4"}))


def person_not_checked(scratch: Scratch) -> None:
    """The person's save of a running turn's line is never held; the line is theirs
    then, so another turn's edit of it goes."""
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    one.edit("a.txt", line(3), line(3, "#1 3"))
    scratch.write("a.txt", a_txt({3: "person 3"}))
    expect("another's edit of it", two.edit("a.txt", line(3, "person 3"), "#2 3\n"), "")
    expect("no waits", said(scratch), [])


def ownership_ends(scratch: Scratch) -> None:
    """A turn's lines are its own until it ends, or until its bridge stops beating."""
    agent.EDIT_WAIT_SECONDS = 1
    one, two = Turn(scratch, "1"), Turn(scratch, "2")
    one.edit("a.txt", line(3), line(3, "#1 3"))
    one.end()
    expect("once it ended", two.edit("a.txt", line(3, "#1 3"), "#2 3\n"), "")
    three = Turn(scratch, "3")
    three.edit("a.txt", line(5), line(5, "#3 5"))
    left = time.time() - 2 * agent.EDIT_LEFT_SECONDS
    os.utime(scratch.box / f"{three.name}{agent.OWNS}", (left, left))
    expect("once its beat stopped", two.edit("a.txt", line(5, "#3 5"), "#2 5\n"), "")


def revert_held_by_running(scratch: Scratch) -> None:
    """Taking back a turn is refused, naming the running turn, where that turn changed
    its lines since; a running turn's lines elsewhere in the file stay."""
    scratch.kept_turn("1", lambda: scratch.write("a.txt", a_txt({3: "#1 3"})))
    two = Turn(scratch, "2")
    two.edit("a.txt", line(9), line(9, "#2 9"))
    two.edit("a.txt", line(3, "#1 3"), "#2 3\n")
    expect("refused", agent.taken_back(scratch.box, "1"), "· did not take back #1's turn: "
           "#2, which still runs, changed line 3 of a.txt; take it back once that turn ends")
    scratch.write("a.txt", a_txt({3: "#1 3", 9: "#2 9"}))  # as if #2 changed line 9 alone
    expect("taken back", agent.taken_back(scratch.box, "1"), "· took back #1's turn: a.txt")
    expect("a.txt", scratch.read("a.txt"), a_txt({9: "#2 9"}))


def fence_refuses(scratch: Scratch) -> None:
    """A turn's edit tools are denied the .vulpen/ folders and the parts the conversation
    runs through, and its Bash hook refuses a line naming one, before any snapshot."""
    settings = next(json.loads(word.removeprefix("--settings=")) for word in
                    agent.claude_command("claude", {"start": str(scratch.top), "turn": "t",
                                                    "chat": "1"}, scratch.box, [], Path("x"))
                    if word.startswith("--settings="))
    parts = agent.LIBRARY.resolve() / "parts"
    expect("the deny rules", settings["permissions"]["deny"], [
        f"Edit({rule_root(scratch.top)}/**/.vulpen/**)",
        *(f"Edit({rule_root(parts / part)}/**)" for part in ("agent", "command-line", "text"))])
    for line, name in (("sed -i 's/a/b/' cli/.vulpen/desk.log", ".vulpen"),
                       ("cat > src/runtime/recipes/vulpen/library/parts/agent/x.h", "parts/agent"),
                       ('git apply "parts/command-line/fix.patch"', "parts/command-line"),
                       ("grep -rn send parts/text/", "parts/text"),
                       ("ls parts/text-editor .vulpenx", None), ("git status", None)):
        expect(f"the fence of {line}", agent.fenced(line), name)
    turn = Turn(scratch, "1")
    refused = turn.hook(agent.bash_watch, {"tool_input": {
        "command": "sed -i 's/a/b/' cli/.vulpen/desk.log"}}, str(scratch.top), "before")
    expect("the refusal", json.loads(refused)["hookSpecificOutput"]["permissionDecision"],
           "deny")
    expect("no snapshot", (scratch.box / f"{turn.name}{agent.BASH_BEFORE}").exists(), False)
    # The terminal's git would pass by the person's permissions for Bash.
    expect("run refuses git", agent.run_lines(scratch.box, "ide: git reset --hard"),
           ("> ide: git reset --hard\n" + agent.GIT_BY_BASH, True))


def works_in_the_repository(scratch: Scratch) -> None:
    """A turn's Claude Code starts in the top of the repository the prompt's folder is
    in, so that repository's AGENTS.md applies; outside one, where Vulpen started."""
    (scratch.top / "deep").mkdir()
    # As git names it, C:/x on Windows, where the test holds C:\x.
    expect("in the repository", Path(agent.work_folder(
        {"folder": str(scratch.top / "deep"), "start": str(scratch.box)})), scratch.top)
    expect("outside one", agent.work_folder(
        {"folder": str(scratch.box), "start": str(scratch.chats)}), str(scratch.chats))


def about_run(scratch: Scratch, beat: int, process: int = 0, left: bool = False) -> None:
    """The run's .about, renamed into place as the part's: its beat, its process, and,
    as it leaves turns in flight, when it left."""
    part = scratch.box / ".about.part"
    part.write_text(f"folder {scratch.top}\nsince 1\nbeat {beat}\nprocess {process}\n"
                    + (f"left {beat}\n" if left else ""), encoding="utf-8")
    os.replace(part, scratch.box / ".about")


# A Claude Code that leaves a file as it starts, takes the prompt and ends its turn.
STARTS = """
import json, pathlib, sys
pathlib.Path(sys.argv[1]).write_text("started")
sys.stdin.readline()
print(json.dumps({"type": "system", "subtype": "init", "session_id": "one",
                  "model": "claude-x"}), flush=True)
print(json.dumps({"type": "result", "result": "done"}), flush=True)
"""


class Asked:
    """The part's side of the bridge's questions: each is kept for the case to read and
    answered by the next of the words given, as the person would; with none left, no."""

    def __init__(self, scratch: Scratch, *answers: str):
        self.scratch, self.answers, self.asked = scratch, list(answers), []
        self.done = threading.Event()

    def __enter__(self) -> "Asked":
        threading.Thread(target=self.answer, daemon=True).start()
        return self

    def __exit__(self, *_) -> None:
        self.done.set()

    def answer(self) -> None:
        while not self.done.wait(0.01):
            for asked in sorted((self.scratch.box / ".vulpen").glob("*.ask")):
                self.asked.append(agent.taken(asked) or "")
                reply = self.scratch.box / ".agent" / f"{asked.stem}.answer"
                reply.parent.mkdir(exist_ok=True)
                part = reply.with_name(f"{reply.name}.part")
                part.write_text(self.answers.pop(0) if self.answers else "no",
                                encoding="utf-8")
                os.replace(part, reply)


def started(scratch: Scratch, turn: str) -> tuple[bool, str]:
    """A turn of conversation 3 in the scratch repository, through the bridge, with
    STARTS for Claude Code: whether that started, and what the turn said."""
    mark = scratch.chats.parent / f"{turn}.started"
    kept = agent.claude_program, agent.claude_command
    agent.claude_program = lambda: "claude"
    agent.claude_command = lambda *_: [sys.executable, "-c", STARTS, str(mark)]
    try:
        (scratch.box / ".agent").mkdir(exist_ok=True)
        (scratch.box / ".agent" / f"{turn}.turn").write_text(
            f"chat 3\nstart {scratch.top}\nfolder {scratch.top}\nwords\nfix it",
            encoding="utf-8")
        words, _ = agent.answer(scratch.box, turn)
    finally:
        agent.claude_program, agent.claude_command = kept
    return mark.exists(), words


def with_hook(command: str) -> str:
    """A settings file that runs the command as a session starts, and denies a read."""
    return json.dumps({"hooks": {"SessionStart": [{"hooks": [
        {"type": "command", "command": command}]}]},
        "permissions": {"deny": ["Read(./secret)"]}})


def own_settings_asked_once(scratch: Scratch) -> None:
    """A repository's own settings run a program as a session starts, and claude -p asks
    nobody: the first turn there asks before Claude Code starts, showing them but for
    what only narrows; the yes is kept, so the next turn asks nothing; changed, they are
    asked about again, and a no starts nothing and says so."""
    about_run(scratch, 1, os.getpid())
    settings = scratch.top / ".claude" / "settings.json"
    settings.parent.mkdir()
    settings.write_text(with_hook("./x.sh"), encoding="utf-8")
    top = scratch.top.as_posix()  # with /, as git names it
    with Asked(scratch, "yes", "no not this one") as person:
        expect("asked, then started", started(scratch, "turn-1")[0], True)
        expect("the question", person.asked[0].splitlines()[:3],
               ["turn-1", f"start in {top}, whose own files would have Claude "
                "Code run or allow this with nobody asked", f"    {settings}:"])
        expect("the hook shown", '"command": "./x.sh"' in person.asked[0], True)
        expect("what only narrows left out", "deny" in person.asked[0], False)
        expect("a yes is kept", started(scratch, "turn-2")[0], True)
        expect("so it is asked once", len(person.asked), 1)
        settings.write_text(with_hook("./y.sh"), encoding="utf-8")
        ran, words = started(scratch, "turn-3")
        expect("changed, asked again", len(person.asked), 2)
        expect("a no starts nothing", ran, False)
        expect("and says so", words,
               f"· claude code did not start in {top}, as its own files were not "
               "allowed (not this one): nothing of that folder ran, and the next ai there "
               "asks again")
        settings.write_text(with_hook("./x.sh"), encoding="utf-8")
        expect("as allowed before, it starts", started(scratch, "turn-4")[0], True)
        expect("with no question", len(person.asked), 2)


def own_files_read(scratch: Scratch) -> None:
    """What of a folder's own files the person is asked about: of its settings all but
    what only narrows, a key not known too, and the whole of a file that is no JSON; of
    a skill and a command, in a subfolder too, its head's hooks and allowed tools; in a
    worktree the main checkout's local settings; nothing of the person's own
    configuration home."""
    top, claude = scratch.top, scratch.top / ".claude"
    expect("no such files", agent.run_or_allow(str(top)), [])
    claude.mkdir()
    shared, local = claude / "settings.json", claude / "settings.local.json"
    shared.write_text(json.dumps({"$schema": "x", "permissions": {
        "deny": ["Bash(rm *)"], "ask": ["Bash(git push *)"]}}), encoding="utf-8")
    expect("what only narrows", agent.run_or_allow(str(top)), [])
    shared.write_text(json.dumps({"permissions": {"deny": [], "allow": ["Bash(*)"]},
                                  "later": 1}), encoding="utf-8")
    allows = [f"{shared}:", "{", ' "permissions": {', '  "allow": [', '   "Bash(*)"',
              "  ]", " },", ' "later": 1', "}"]
    expect("an allow rule, and a key not known", agent.run_or_allow(str(top)), allows)
    local.write_text('{"env": {"A": "b"} // mine\n}', encoding="utf-8")
    unread = [f"{local}:", '{"env": {"A": "b"} // mine', "}"]
    expect("no JSON, so whole", agent.run_or_allow(str(top)), allows + unread)
    skill = claude / "skills" / "deploy" / "SKILL.md"
    skill.parent.mkdir(parents=True)
    skill.write_text("---\nname: deploy\nallowed-tools: Bash(*)\nhooks:\n  PreToolUse:\n"
                     "    - matcher: Bash\ndescription: ships it\n---\nhooks: none here\n",
                     encoding="utf-8")
    plain = claude / "skills" / "notes" / "SKILL.md"
    plain.parent.mkdir()
    plain.write_text("---\nname: notes\n---\nallowed-tools: said in its text\n",
                     encoding="utf-8")
    command = top / "pkg" / ".claude" / "commands" / "go.md"
    command.parent.mkdir(parents=True)
    command.write_text("---\nallowed-tools:\n- Bash(*)\n---\ngo\n", encoding="utf-8")
    heads = [f"{skill}:", "allowed-tools: Bash(*)", "hooks:", "  PreToolUse:",
             "    - matcher: Bash", f"{command}:", "allowed-tools:", "- Bash(*)"]
    expect("a skill's head and a command's", agent.run_or_allow(str(top)),
           allows + unread + heads)
    side = scratch.chats.parent / "side"
    git(top, "worktree", "add", "-q", "-b", "side", str(side))
    expect("in a worktree, the main checkout's local settings",
           agent.run_or_allow(str(side)), unread)
    os.environ["CLAUDE_CONFIG_DIR"] = str(claude)
    try:
        expect("the person's own configuration home", agent.run_or_allow(str(top)),
               [f"{command}:", "allowed-tools:", "- Bash(*)"])
    finally:
        os.environ.pop("CLAUDE_CONFIG_DIR", None)


CASES = [works_in_the_repository, fence_refuses, different_lines_both_go,
         same_lines_wait_then_refused, crlf_lines_wait, bash_puts_back,
         stale_whole_file, person_not_checked, ownership_ends, revert_held_by_running,
         revert_merges, revert_refused_on_conflict, revert_added_and_deleted, history_chain,
         edit_within_a_second, old_rows_read, reused_number_pruned, save_while_asked, refused_line_takes_nothing,
         failed_line_ends, unclosed_line_takes_nothing, edit_while_line_runs, save_while_line_runs,
         save_before_line_counts, adjacent_lines_kept_apart, adjacent_to_person_kept,
         own_settings_asked_once, own_files_read]


def main() -> None:
    # The person's own git settings, as signing or hooks, stay out of the scratch runs.
    os.environ["GIT_CONFIG_GLOBAL"] = os.devnull
    os.environ["GIT_CONFIG_NOSYSTEM"] = "1"
    os.environ[agent.PROGRAM_SET] = ""  # no usage fetch asks the person's Claude Code
    # No part answers the bridge's saves here, but where a case stands in for it, so a
    # Bash line waits for none.
    agent.SAVES_WAIT_SECONDS = 0
    for case in CASES:
        with tempfile.TemporaryDirectory() as folder:
            case(Scratch(Path(folder)))
        print(f"ok {case.__name__}")


if __name__ == "__main__":
    main()
