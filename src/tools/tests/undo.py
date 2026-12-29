#!/usr/bin/env python3
"""Fail when undo or redo brings back the graph or a file other than it was.

undo takes back the last line a person ran, and redo runs it again: the graph's edits
and the files the line made, removed, moved or copied. Gone wrong, a person finds out only
when the file they wanted back is not there, or a node comes back without its folder, or a
restart brings back the lines undo took.

The CLI takes the lines on standard input, as typed, in a project made in a temporary
folder: a file of three lines, sourced, is taken back as the one step it is, so the
session log saved after it holds none of them, as a restart replays that log (V08); a
node holding a file of known text is removed with it and brought back; a copy
of it, moved into a group, is taken back step by step and run again; a param set is taken
back; a file copied alone is taken back and copied again. Then a file copied and saved
is taken back with its save, so the project's save point goes back with it: view close
must close it, as nothing differs from that point any more, where a save point left
behind would refuse and its force put back the file taken back. Each undo and redo must
answer, nothing may be refused, and the project's folder must hold each file with its
text, but the one taken back, and its manifest each node, but the param taken back.

Each view keeps its own steps, so one view's undo must not take back what another's later
step relies on: a project copied, with a file, and the copy loaded by the start view, the
copy's undo must be refused, naming the load, and the copy keep its file.

A project named after the cli's view gets the lines typed, as the run says at its start;
and the first line of a run that makes a node of the start view's own, which a person may
take for a project of theirs, says so once, naming the undo that takes it back.

Usage: python3 src/tools/tests/undo.py VULPEN
"""
import sys
import tempfile
from pathlib import Path

from harness import ROOT, problems, run, undrop

CLI = ROOT / "src" / "runtime" / "recipes" / "vulpen" / "cli" / "view.vlp"
SEED = "the text undo must bring back\n"
SCRIPT = """\
view new {project}
new a/ g/
source {sourced}
undo
log save {log}
copy {seed} a/seed.txt
remove force a/
undo
copy a/ b/
rename b/ g/b/
undo
undo
redo
param set a speed 2
undo
undo
redo
copy {seed} a/again.txt
undo
redo
view save
copy {seed} a/third.txt
view save
undo
undo
view close
"""
UNDID, REDID = 9, 3  # the answers the script's lines give
SHARED = """\
view new {project}
copy {seed} seed.txt
copy {project} {copy}
: view load {copy}
{name}: undo
quit force
"""
STARTED = """\
info a
: node add shot
: node add other
: undo
: undo
view close
quit
"""
# Closed before the quit, as SCRIPT's: a node whose build has not ended ends a run with 1.
TOLD = "that changed cli, the view vulpen started with"
# The speeds the sourced file's lines set, each its own group of the session log. The
# file's lines name the project, as a file's lines naming none go to the start view.
SOURCED = ("731", "732", "733")


def main() -> None:
    vulpen = sys.argv[1]
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(temporary)
        project = folder / "undone"
        (folder / "seed.txt").write_text(SEED, encoding="utf-8")
        (folder / "sourced.txt").write_text(
            "".join(f"undone: param set a speed {speed}\n" for speed in SOURCED),
            encoding="utf-8")
        log = folder / "sourced.log"
        script = SCRIPT.format(project=project, seed=folder / "seed.txt",
                               sourced=folder / "sourced.txt", log=log)
        code, output = run(vulpen, [CLI, "--fps", "0"], typed=script, timeout=120)
        undrop(output)  # what its quit force set aside
        failures = []
        if code != 0 or problems(output) or "{!!!}" in output:
            failures.append(f"the run failed or refused a line, exit {code}")
        undid, redid = output.count("undid "), output.count("redid ")
        if (undid, redid) != (UNDID, REDID):
            failures.append(f"{undid} undid and {redid} redid answered, where the lines "
                            f"ask {UNDID} and {REDID}")
        for kept in ("a/seed.txt", "b/seed.txt", "a/again.txt"):
            file = project / kept
            if not file.is_file() or file.read_text(encoding="utf-8") != SEED:
                failures.append(f"{kept} is not there with its text")
        logged = log.read_text(encoding="utf-8") if log.is_file() else ""
        if not log.is_file():
            failures.append("log save wrote no sourced.log")
        elif any(f"speed {speed}" in logged for speed in SOURCED):
            failures.append(f"the session log keeps sourced lines undo took back:\n{logged}")
        if (project / "a" / "third.txt").exists():
            failures.append("a/third.txt is there, which undo took back")
        if (project / "g" / "b").exists() or not (project / "g").is_dir():
            failures.append("the group's folder is not as the last undo left it")
        manifest = (project / "view.vlp").read_text(encoding="utf-8") \
            if (project / "view.vlp").is_file() else ""
        if any(f'[node "{node}"]' not in manifest for node in ("a", "b", "g")) or \
                "speed" in manifest:
            failures.append(f"the manifest is not the graph undo left:\n{manifest}")
        script = SHARED.format(project=folder / "shared", seed=folder / "seed.txt",
                               copy=folder / "copied", name="shared")
        code, said = run(vulpen, [CLI, "--fps", "0"], typed=script, timeout=120)
        undrop(said)
        copied = folder / "copied" / "seed.txt"
        # The refused undo was piped, so the run ends with 1, its last line naming it.
        if code != 1 or said.count("{!!!}") != 2 or "`: undo` takes it back first" not in \
                said or "a piped line was refused: shared: undo" not in said:
            failures.append("undo of a copy another view loaded was not refused naming "
                            "the load")
        if not copied.is_file() or copied.read_text(encoding="utf-8") != SEED:
            failures.append("the copy another view loaded lost its file to undo")
        output += said
        code, said = run(vulpen, [CLI, project / "view.vlp", "--fps", "0"], typed=STARTED,
                         timeout=120)
        if code != 0 or "lines go to undone now" not in said or "{!!!}" in said:
            failures.append(f"lines did not go to the project the start named, exit {code}")
        if said.count(TOLD) != 1 or "`: undo` takes it back" not in said:
            failures.append(f"the start view's first change was told {said.count(TOLD)} "
                            f"times, not once")
        output += said
    if failures:
        sys.exit("undo: " + "; ".join(failures) + f"\n{output}")


if __name__ == "__main__":
    main()
