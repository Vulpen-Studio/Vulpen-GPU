#!/usr/bin/env python3
"""Make every example again as a person types it, and fail where a copy differs.

Make every example project again, as projects/re-<example>, from the terminal alone, as
a person would type it (V06), with mistakes made on purpose and put right; then check
each copy against its example: its manifest, its files, and that it runs. Then, in a
project of its own, what a person may not expect to matter: the editor holding a file a
line renames, moves or another program changes, a count a digit too long, a folder that
holds a running view's; in another, every set of a draw's five stages, a node each: the
whole draws draw, and the rest warn naming what they lack; and in another, params and
ports added by lines, typed and through the menus, which list only what a line may take,
into shaders and into a node's C++.

The run is the cli hosting the ide with no window (V07), from the repository's top, so the
live build compiles each node as it comes, as in a person's run; the lines go to the cli's
terminal on standard input, or are typed into the ide's terminal as keys. Each line is
expected to run, or to be refused naming why. A finding is a line that does otherwise, a
problem that stays once a copy is built, a warning, a live build that fails on files
still there, a validation message or a sanitizer report (RVK00, A03), vulpen ending or
hanging, or its exit at the end other than 0, or 1 for a line sent to be refused. The
copies go before the run and, without --keep, after it; what the run
rewrites in .vulpen/ folders as panels move and the graph zooms is put back, and the
panels and projects a person's ide kept, which the run starts without, as the manifests
have them, come back after it too. What vulpen
said is kept, in examples-replay.log beside the binary unless --said names a file.

It refuses to run while another vulpen of this tree runs, as both would build into out/
and write the .vulpen/ folders.

Usage: python3 src/tools/examples-replay.py BINARY [--only NAME,...] [--keep]
                                                     [--said FILE]
"""
import argparse
import itertools
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import zlib
from collections.abc import Callable
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "tests"))
from harness import PROBLEM  # noqa: E402 (the tests' folder is no package)

ROOT = Path(__file__).resolve().parents[2]
PROJECTS = ROOT / "projects"
COPY = "re-"           # a copy's name: re-<example>
# For a frame, or the run's end. A line waits while the ide makes a new project's desk,
# some 150 commands at one a frame. That took 100 seconds on a laptop's GPU hosting ten
# projects beside check.py full's sweep, and two minutes with more running there.
TIMEOUT_S = 600
POLL_S = 0.01
FRAMES_A_LINE = 3      # at least, from one line to the next
SETTLE_FRAMES = 30     # a window of frames, as the live build goes on beside them
SETTLE_S = 0.5         # between windows, so the live build's watch sees each change
SETTLE_ROUNDS = 240    # at most, before the build counts as never idle
QUIT_S = 3             # for quit to end the run, before quit force
TAIL_LINES = 20        # of what vulpen said last, when it ends or hangs
ERROR = "{!!!}"
# A draw's five stages, by a letter each, in the order the draw runs them.
STAGES = {"v": ".vert", "c": ".tesc", "e": ".tese", "g": ".geom", "f": ".frag"}
# What the ide keeps of a person's session: the file each desk keeps of itself beside
# its view's, which it would come by; the projects it left hosted, which the start
# view's keeps, and it would host again; and its font's zoom, which the library's part
# keeps. Lines typed into a terminal zoomed far in did not all run.
SESSION_FILES = ("desk.log", "hosted.log", "font.ini")
SETUP = f"""view add ide {ROOT}/src/runtime/recipes/vulpen/ide/view.vlp
node add cli.snapshot recipe=snapshot
connect snapshot ide: cli.snapshot.picture
"""


@dataclass
class Step:
    """Lines sent together, in one frame, and what they should do: run (refused None) or
    be refused, by the line or by a node as it binds, naming the words given; typed into
    the ide's terminal when ide. Once the live build is idle when settled, so a node is
    bound, or no build reads the files the lines remove; another program writes a line
    at the end of the file elsewhere names first, as the person's own editor would."""
    lines: list[str]
    refused: str | None = None
    ide: bool = False
    settled: bool = False
    elsewhere: str | None = None


def ok(*lines: str) -> Step:
    return Step(list(lines))


def no(line: str, why: str) -> Step:
    return Step([line], why)


def typed(line: str, refused: str | None = None) -> Step:
    """A line typed into the terminal of the ide's desk shown, the example's, given the
    keys first by the line F2 sends, as a person presses it, since open gives the focus to
    the editor."""
    return Step([line], refused, ide=True)


def settled(*lines: str, refused: str | None = None) -> Step:
    return Step(list(lines), refused, settled=True)


def gone(project: str) -> Step:
    """A project closed and deleted, once no build reads its files, as a build that
    loses them half way fails (the report's open call on what the live build builds)."""
    return settled(f"view remove {project}")


@dataclass
class Example:
    """An example made again, or, not compared, a project only to try lines in, which
    its own check may judge in place of the comparison."""
    name: str
    steps: list[Step] = field(default_factory=list)
    compared: bool = True
    check: "Callable[[Example, Run, list[Finding]], None] | None" = None

    @property
    def copy(self) -> str:
        return COPY + self.name


def folder_of(project: str) -> Path:
    """A project's folder: in projects/, or in a folder there that groups projects, as
    triangles/ does; in projects/ for one not made yet."""
    for folder in (PROJECTS / project, *PROJECTS.glob(f"*/{project}")):
        if (folder / "view.vlp").exists():
            return folder
    return PROJECTS / project


def at(example: str, *parts: str) -> str:
    """A path whole, as a line takes it wherever the prompt is, since a path typed counts
    from the folder the prompt shows, which moves with the view lines go to."""
    return "/".join((folder_of(example).as_posix(), *parts))


def swapped(example: str, node: str, made: list[str], wanted: list[str]) -> list[Step]:
    """The files new wrote removed, and the example's copied in: one copied over a file
    there first, which is refused."""
    copy, folder = COPY + example, node.replace(".", "/")
    steps = []
    clash = next((name for name in wanted if name in made), None)
    if clash:
        steps.append(no(f"copy {at(example, folder, clash)} {at(copy, folder, clash)}",
                        "is there already"))
    steps.append(ok(*(f"remove {at(copy, folder, name)}" for name in made)))
    steps.append(ok(*(f"copy {at(example, folder, name)} {at(copy, folder, name)}"
                      for name in wanted)))
    return steps


def files_of(example: str, node: str) -> list[str]:
    folder = folder_of(example) / node.replace(".", "/")
    return sorted(path.name for path in folder.iterdir() if path.is_file())


def manifest_of(example: str) -> tuple[list[tuple[str, list[str]]], list[list[str]]]:
    """The example's nodes, each with its words as node set takes them, and its
    connections, each its name, its writer and its readers, in the manifest's order."""
    nodes, connections, section = [], [], ""
    for line in comparable(folder_of(example) / "view.vlp"):
        if line.startswith("["):
            section = line.split()[0]
            if section == "[node":
                nodes.append((line.split('"')[1], []))
            elif section == "[connection":
                connections.append([line.split('"')[1]])
        elif section == "[node":
            key, value = line.split(" = ", 1)
            nodes[-1][1].append(f"{key}={value}")
        elif section == "[connection":
            connections[-1].append(line.split(" = ", 1)[1])
    return nodes, connections


def made(example: str, node: str) -> list[Step]:
    """A node started by new, a file for each of the example's node, each the least that
    builds and runs, then swapped for the example's."""
    folder, files = node.replace(".", "/"), files_of(example, node)
    return [ok("new " + " ".join(at(COPY + example, folder, name) for name in files)),
            *swapped(example, node, files, files)]


def lacking(stages: str) -> list[str]:
    """What a set of draw stages, by their letters, lacks to draw: a .vert, a tessellation
    stage's other half and a .frag, as vulpen's missing_stages names them."""
    missing = [] if "v" in stages else [STAGES["v"]]
    if ("c" in stages) != ("e" in stages):
        missing.append(STAGES["e" if "c" in stages else "c"])
    return missing + ([] if "f" in stages else [STAGES["f"]])


def drew(png: Path) -> bool:
    """Whether a snapshot shows more than black: each row of a PNG holds its filter's byte,
    then only 0s for an all-black picture, whatever the filters, as each predicts a pixel
    from those before it."""
    data = png.read_bytes()
    width, at, packed = int.from_bytes(data[16:20], "big"), 8, b""
    while at < len(data):
        size = int.from_bytes(data[at:at + 4], "big")
        if data[at + 4:at + 8] == b"IDAT":
            packed += data[at + 8:at + 8 + size]
        at += 12 + size
    rows, row = zlib.decompress(packed), 1 + 3 * width  # 8 bits each of red, green, blue
    return any(any(rows[start + 1:start + row]) for start in range(0, len(rows), row))


def stages_checked(example: Example, run: "Run", findings: list["Finding"],
                   shots: dict[str, Path]) -> None:
    """Once the build is idle and the last snapshot saved, every set as it binds: each
    whole draw drew its picture, and every other set warned, in the example, naming the
    files new writes to make it whole, a lone .vert or .frag that too; nothing else as the
    last line binds them all again, and none refused. Then the project goes."""
    said = run.send(settled("disconnect stage"))
    # A warning is said once, as its node first binds, until that node changes (A02), so
    # the sets' warnings are looked for in all the example said.
    with run.said.open(errors="replace") as text:
        text.seek(run.begun)
        warned = bound(text.read().splitlines(), example.copy)
    wanted = ["node shot: picture samples no image"]
    for name in ("".join(letters) for count in range(1, len(STAGES) + 1)
                 for letters in itertools.combinations(STAGES, count)):
        if missing := lacking(name):
            named = " or ".join(filter(None, (", ".join(missing[:-1]), missing[-1])))
            paths = " ".join(f"{name}/{name.capitalize()}{stage}" for stage in missing)
            wanted.append(f"node {name}: draws nothing yet, as its folder holds no {named}: "
                          f"new {paths} writes {'one' if len(missing) == 1 else 'them'}")
    problems = bound(said, example.copy)
    findings.extend(Finding(example.name, "a set of stages met what it should not", [met])
                    for met in problems if not any(want in met for want in wanted))
    findings.extend(Finding(example.name, "a set of stages did not warn so", [want])
                    for want in wanted if not any(want in met for met in warned))
    findings.extend(Finding(example.name, f"{name} drew no picture", [str(shot)])
                    for name, shot in shots.items() if not shot.exists() or not drew(shot))
    run.send(gone(example.copy))


def fields_of(shader: Path) -> list[tuple[str, str]]:
    """The fields a shader's live pass block declares, as `type name;` rows, in order."""
    rows, inside = [], False
    for line in shader.read_text().splitlines():
        code = line.strip()
        if code.startswith("//"):
            continue
        if code.startswith("layout(") and "uniform Pass" in code:
            inside = True
        elif inside and code.startswith("}"):
            break
        elif inside and (field := re.match(r"(\w+)\s+(\w+);", code)):
            rows.append((field[1], field[2]))
    return rows


# What the lines write into a node's C++, by its file: the rows bind() gets and the
# members they assign, and a contract's include, each live once.
CPP_ROWS = {
    "w/W.cpp": ['#include "contracts/Corner.h"', '_speed = node.param<float>("speed");',
                '_corner = &node.output<VP_VIEW::Corner>("corner");', "float _speed{};",
                "VP_VIEW::Corner *_corner = nullptr;"],
    "r/R.cpp": ['#include "contracts/Corner.h"', '_phase = node.value<float>("phase");',
                '_results = node.readback<float>("results");',
                '_corner = &node.input<VP_VIEW::Corner>("corner");',
                "VP::Value<float> _phase;", "VP::Readback<float> _results;",
                "const VP_VIEW::Corner *_corner = nullptr;"],
}


def declare_checked(example: Example, run: "Run", findings: list["Finding"]) -> None:
    """Once built, every node binds with nothing to say, as each field a line declared is
    set or connected, and each line a node's C++ got builds and binds; the two shaders
    of a node hold one pass block, in one order; the C++ holds each row once, live; the
    files the menus offered are those made, and the connections those the lines made."""
    said = run.send(settled("param set n tint 0.6"))
    if problems := bound(said, example.copy):
        findings.append(Finding(example.name, "a node met a problem once built", problems))
    folder = PROJECTS / example.copy
    wanted = {"n/N.vert": [("float", "tint"), ("float", "scale"), ("Texture", "picture"),
                           ("vec2", "offset")],
              "b/B.comp": [("FloatsIn", "values"), ("Texture", "seen")],
              "a/A.comp": [("FloatsOut", "results"), ("Image", "canvas")]}
    wanted["n/N.frag"] = wanted["n/N.vert"]
    for name, fields in wanted.items():
        if (held := fields_of(folder / name)) != fields:
            findings.append(Finding(example.name, f"{name}'s pass block differs",
                                    [f"wanted {fields}", f"holds {held}"]))
    for name, wanted_rows in CPP_ROWS.items():
        rows = [row.strip() for row in (folder / name).read_text().splitlines()]
        for row in wanted_rows:
            if rows.count(row) != 1:
                findings.append(Finding(example.name, f"{name} holds {row!r} "
                                        f"{rows.count(row)} times, not once", []))
    made = sorted(path.name for path in (folder / "t").iterdir())
    if made != ["T.frag", "T.tesc", "T.tese", "T.vert"] or not (folder / "u/U.vert").exists():
        findings.append(Finding(example.name, "new made other files than the menus offered",
                                [*made, *(path.name for path in (folder / "u").iterdir())]))
    lines = comparable(folder / "view.vlp")
    for connection in ("from = a.canvas", "to = n.picture", "to = b.seen",
                       "from = a.results", "to = b.values", "from = w.corner",
                       "to = r.corner"):
        if connection not in lines:
            findings.append(Finding(example.name, f"no {connection} saved", lines))
    run.send(gone(example.copy))


# The files of joined, a .cpp made in one line with a .comp and one with a draw, by path:
# the rows of the ways each pair is joined by, live once each, a row's code without its
# comment; and what its comments name, its node in the lines they give and, in a shader,
# its C++.
JOINED = {
    "wave/Wave.cpp": (["#include <iostream>", '_phase = node.value<float>("phase");',
                       '_results = node.readback<float>("results");',
                       "frame.set(_phase, static_cast<float>(frame.seconds()));",
                       "VP::Value<float> _phase;", "VP::Readback<float> _results;"],
                      ["param set wave speed 0.5", "class Wave final"]),
    "wave/Wave.comp": (["pass.results.at[i] = sin(pass.phase + 0.1 * float(i));"],
                       ["param set wave speed 0.5", "from Wave.cpp"]),
    "sway/Sway.cpp": (['_phase = node.value<float>("phase");',
                       "frame.set(_phase, static_cast<float>(frame.seconds()));",
                       "VP::Value<float> _phase;"],
                      ["param set sway speed 0.5", "class Sway final"]),
    "sway/Sway.vert": (["gl_Position.x += 0.25 * sin(pass.phase);"],
                       ["param set sway scale 0.5", "from Sway.cpp"]),
    "sway/Sway.frag": ([], ["param set sway tint 0.5", "from Sway.cpp"]),
}
JOINED_FIELDS = {"wave/Wave.comp": [("float", "phase"), ("FloatsOut", "results")],
                 "sway/Sway.vert": [("float", "phase")], "sway/Sway.frag": []}


def joined_checked(example: Example, run: "Run", findings: list["Finding"],
                   shot: Path) -> None:
    """Once built, both pairs bind with nothing to say; each file holds live the rows of
    the ways it was joined by, once each, and its pass block only their fields; its
    comments name its node and its C++, no placeholder left; and the draw drew."""
    said = run.send(settled(f"param set shot file {shot}"))
    if problems := bound(said, example.copy):
        findings.append(Finding(example.name, "a joined node met a problem once built",
                                problems))
    folder = PROJECTS / example.copy
    for name, (rows, named) in JOINED.items():
        text = (folder / name).read_text()
        live = [row.split("//")[0].strip() for row in text.splitlines()
                if not row.strip().startswith("//")]
        findings.extend(Finding(example.name, f"{name} holds {row!r} live "
                                f"{live.count(row)} times, not once", [])
                        for row in rows if live.count(row) != 1)
        findings.extend(Finding(example.name, f"{name} names no {words!r}", [])
                        for words in named if words not in text)
        findings.extend(Finding(example.name, f"{name} still holds {left!r}", [])
                        for left in ("<node>", "Name.cpp", "class Name ") if left in text)
    for name, fields in JOINED_FIELDS.items():
        if (held := fields_of(folder / name)) != fields:
            findings.append(Finding(example.name, f"{name}'s pass block differs",
                                    [f"wanted {fields}", f"holds {held}"]))
    if not shot.exists() or not drew(shot):
        findings.append(Finding(example.name, "the joined draw drew no picture", [str(shot)]))
    run.send(gone(example.copy))


def examples(scratch: Path) -> list[Example]:
    """Each example as a person might make it again, a different way each, with the
    mistakes a person makes on the way: a line refused at once, or one taken that a
    later line puts right."""
    every = []

    # triangle: its files started by new, swapped for the example's, the words set.
    e = Example("triangle")
    e.steps = [
        no("view new my triangle", "does not fit the usage"),
        ok(f"view new {e.copy}"),
        no(f"view new {e.copy}", e.copy),
        no(f"new {at(e.copy, 'tri.angle')}/", "a node's name holds"),
        no(f"nwe {at(e.copy, 'triangle')}/", "unknown command nwe"),
        *made(e.name, "triangle"),
        no("node set triangle vertex_count=three", "three is not a whole number"),
        no("node set triangle vertex_count=3 invocations=8", "invocations"),
        ok("node set triangle vertex_count=3 instance_count= param=frames_per_turn=600"),
        ok("info triangle"),
        ok("ls"),
        ok("clear"),
        ok("view save"),
    ]
    every.append(e)

    # triangle-shaders: the example's node folder copied in, which adds the node; first
    # to a folder whose name holds a capital, then that node removed, its folder too.
    # The editor opens the copy's shaders, finds in them, moves a tab and writes one.
    # Then the corners' params set on the node the graph selects, a line short of it, the
    # selection filling it in, typed in the ide's terminal too; a misspelled key refused
    # once the build bound the node, which takes any name before; a param taken back and
    # given again.
    e = Example("triangle-shaders")
    shader = at(e.copy, "triangle", "Triangle.vert")
    e.steps = [
        ok(f"view new {e.copy}"),
        ok(f"copy {at(e.name, 'triangle')}/ {at(e.copy, 'Triangle')}/"),
        ok(f"remove force {at(e.copy, 'Triangle')}/"),
        ok(f"copy {at(e.name, 'triangle')}/ {at(e.copy, 'triangle')}/",
           "node set triangle vertex_count=3 param=frames_per_turn=600"),
        no("node set triangle log=loud", "loud"),
        ok(f"open {shader}"),
        ok("find gl_Position"),
        ok("jump main"),
        ok(f"open {at(e.copy, 'triangle', 'Triangle.frag')}"),
        ok(f"tab move {at(e.copy, 'triangle', 'Triangle.frag')} {shader}"),
        ok(f"close {at(e.copy, 'triangle', 'Triangle.frag')}"),
        ok("write"),
        ok("close all"),
        no("param set top 0,-0.5", "does not fit the usage"),
        ok("select triangle"),
        ok("selected"),
        ok("param set top 0,-0.5"),
        ok("param set top_color 1,0,0"),
        settled("param set right_colour 0,1,0", refused="reads no param of that name"),
        no("param unset right_colour", "sets no param right_colour"),
        ok("param set right 0.5,0.5"),
        typed("param set right_color 0,1,0"),
        typed("param set left -0.5,0.5"),
        typed("param set left_color 0,0,1"),
        ok("param unset left_color"),
        ok("param set left_color 0,0,1"),
        ok("info"),
        ok("menu node for triangle"),
        ok("menu"),
        ok("select"),
        ok("view save"),
    ]
    every.append(e)

    # triangle-twin: the shared folder, first copied where it makes a node, which goes
    # whole, folder too, and then where the view's shared code is.
    e = Example("triangle-twin")
    e.steps = [
        ok(f"view new {e.copy}"),
        ok(f"copy {at(e.name, 'shared')}/ {at(e.copy, 'share')}/"),
        ok(f"remove force {at(e.copy, 'share')}/"),
        ok(f"copy {at(e.name, 'shared')}/ {at(e.copy, 'shared')}/"),
        ok(f"copy {at(e.name, 'triangle')}/ {at(e.copy, 'triangle')}/",
           "node set triangle vertex_count=3 param=frames_per_turn=600"),
        ok("view save"),
    ]
    every.append(e)

    # triangle-compute: two nodes by new; a port misspelled once the build bound its node,
    # refused naming the ports it reads, then spelled right; three shaders opened, those
    # beside the middle one's tab closed, then the rest.
    e = Example("triangle-compute")
    e.steps = [
        ok(f"view new {e.copy}"),
        *made(e.name, "raster"),
        *made(e.name, "screen"),
        ok("node set raster invocations=65536 param=frames_per_turn=600",
           "node set screen vertex_count=3 instance_count= param="),
        # Once the build is idle: a node it has not built yet takes any port's name, and
        # whether the build ends before this line depends on how fast the lines run.
        settled("connect canvas raster.canvas screen.pictur",
                refused="screen.pictur names no port"),
        ok("connect canvas raster.canvas screen.picture"),
        no("image clear screen.picture", "no image a node's C++ fills"),
        *(ok(f"open {at(e.copy, *path)}") for path in (("raster", "Raster.comp"),
                                                      ("screen", "Screen.vert"),
                                                      ("screen", "Screen.frag"))),
        ok(f"close left {at(e.copy, 'screen', 'Screen.vert')}"),
        ok(f"close right {at(e.copy, 'screen', 'Screen.vert')}"),
        ok("close force"),
        ok("view save"),
    ]
    every.append(e)

    # triangle-wire: the draw made first, then the compute copied in under a wrong name,
    # renamed with its folder and moved before the draw it feeds; the wire made by connect;
    # looked at as the graph goes into a node by cd, and through ls, info and probe stats;
    # the focus let go and given back.
    e = Example("triangle-wire")
    e.steps = [
        ok(f"view new {e.copy}"),
        *made(e.name, "face"),
        ok(f"copy {at(e.name, 'corners')}/ {at(e.copy, 'corner')}/",
           "node set corner invocations=3 param=frames_per_turn=600"),
        no(f"rename {at(e.copy, 'corner')}/ {at(e.copy, 'cor.ners')}/", "no node's folder"),
        ok(f"rename {at(e.copy, 'corner')}/ {at(e.copy, 'corners')}/"),
        no("node move corners corners", "corners"),
        ok("node move corners face"),
        ok("node set face vertex_count=3 instance_count= param="),
        ok("connect angles corners.angles face.angles"),
        ok("cd corners"),
        ok("ls"),
        ok("cd .."),
        no("cd nowhere", "nowhere"),
        ok("cd"),
        ok("select find corners"),
        ok("info"),
        ok("probe stats"),
        # A right press on the graph's ground opens its menu, escape shuts it; the wheel
        # zooms the graph in and out.
        ok("input pointer 760 180", "input button down right", "input button up right"),
        ok("input key down escape", "input key up escape"),
        ok("input pointer 900 150", "input wheel 0 1", "input wheel 0 -1"),
        ok("focus"),
        ok("ide: panel focus terminal"),
        ok("view save"),
    ]
    every.append(e)

    # triangle-files: a node a file, each started by new, a draw split over two nodes; a
    # connection named twice, then one misnamed, let go of and made again.
    e = Example("triangle-files")
    e.steps = [
        ok(f"view new {e.copy}"),
        ok(f"copy {at(e.name, 'contracts')}/ {at(e.copy, 'contracts')}/"),
        *made(e.name, "clock"),
        *made(e.name, "corners"),
        *made(e.name, "face"),
        *made(e.name, "blend"),
        ok("node set clock param=frames_per_turn=600", "node set corners param=",
           "node set face vertex_count=3 instance_count= param="),
        ok("connect spin clock.spin corners.spin"),
        no("connect spin corners.corners face.corners", "two connections are named spin"),
        ok("connect corner corners.corners face.corners"),
        ok("disconnect corner"),
        ok("connect corners corners.corners face.corners"),
        ok("connect color face.color blend.color"),
        ok("view save"),
    ]
    every.append(e)

    # triangle-points: a node holding nodes, brought by one copy with their words, moved
    # about and back into the example's order; one let go of, its folder kept, and taken
    # back by node add.
    e = Example("triangle-points")
    words = {"top": "param=at=0,-0.5 param=color=1,0,0",
             "right": "param=at=0.5,0.5 param=color=0,1,0",
             "left": "param=at=-0.5,0.5 param=color=0,0,1"}
    e.steps = [
        ok(f"view new {e.copy}"),
        ok(f"copy {at(e.name, 'contracts')}/ {at(e.copy, 'contracts')}/"),
        ok(f"copy {at(e.name, 'corners')}/ {at(e.copy, 'corners')}/",
           *(f"node set corners.{corner} invocations=1 {set}" for corner, set in words.items())),
        ok("node move corners.top corners.left"),
        ok("node move corners.right corners.left"),
        ok(f"copy {at(e.name, 'face')}/ {at(e.copy, 'face')}/",
           "node set face vertex_count=3 param=frames_per_turn=600"),
        ok("node remove keep corners.left"),
        no(f"remove {at(e.copy, 'corners')}/", "where undo brings them back from"),
        ok(f"node add corners.left invocations=1 {words['left']}"),
        ok("node move corners.left face"),
        *(ok(f"connect {corner} corners.{corner}.corner face.{corner}") for corner in words),
        ok("view save"),
    ]
    every.append(e)

    # wave: two nodes by new; the words from a file of lines, sourced; a port misspelled
    # once the build bound its node, refused naming the ports it reads, then spelled
    # right; the panels moved about: the output panel beside the outermost dock, at the
    # window's left, but not into it, as a dock holds no tabs, refused into the graph's,
    # as a panel holds one kind, and beside it, a project made while it is there; a file
    # the editor shows into an editor beside it, that editor's panel into the first's,
    # which then holds both, and out again; the modes switched, the graph zoomed and
    # arranged.
    e = Example("wave")
    desk = f"ide.desks.{e.copy}"  # the copy's desk, shown as it is current
    lines = scratch / "wave-words.txt"
    # A file's lines go to the start view, unless they name one, as a log's.
    lines.write_text(f"{e.copy}: node set wave invocations=1024 param=amplitude=1.0 "
                     "param=speed=0.02\n"
                     f"{e.copy}: node set probe invocations=8 param=step=128 param=every=60 "
                     "log=info\n")
    e.steps = [
        ok(f"view new {e.copy}"),
        *made(e.name, "wave"),
        *made(e.name, "probe"),
        no("source nowhere.txt", "nowhere.txt"),
        ok(f"source {lines}"),
        # Once the build is idle: a node it has not built yet takes any port's name, and
        # whether the build ends before this line depends on how fast the lines run.
        settled("connect values wave.values probe.value",
                refused="probe.value names no port"),
        ok("connect values wave.values probe.values"),
        ok(f"ide: panel maximize {desk}.graph-panel"),
        ok(f"ide: panel maximize {desk}.graph-panel"),
        ok(f"ide: panel hide {desk}.editor-panel"),
        ok(f"ide: panel show {desk}.editor-panel"),
        no(f"ide: panel move {desk}.output-panel ide.palette bottom", "not ide.palette"),
        no(f"ide: panel move {desk}.output-panel {desk}.dock middle", "holds no tabs"),
        ok(f"ide: panel move {desk}.output-panel {desk}.dock left"),
        no(f"ide: panel move {desk}.output-panel {desk}.graph-panel middle",
           "holds one kind"),
        ok(f"ide: panel move {desk}.output-panel {desk}.graph-panel right"),
        ok(f"view new {e.copy}-two"),
        gone(f"{e.copy}-two"),
        ok(f"view switch {e.copy}"),
        ok(f"open {at(e.copy, 'wave', 'Wave.comp')}"),
        ok(f"open {at(e.copy, 'probe', 'Probe.comp')}"),
        ok(f"ide: panel move {desk}.editor-panel {desk}.editor-panel right"),
        no(f"ide: panel move {desk}.editor2-panel {desk}.graph-panel middle",
           "holds one kind"),
        ok(f"ide: panel move {desk}.editor2-panel {desk}.editor-panel middle"),
        # A panel moved into itself adds a tab of its kind, as its + does: a graph's copy,
        # whose tab's x takes it away again.
        ok(f"ide: panel move {desk}.graph-panel {desk}.graph-panel middle"),
        ok(f"ide: panel hide {desk}.graph2.graph"),
        # A graph splits off a copy beside itself, with a terminal of its own, which
        # panel hide hides and keeps, and panel close takes away again.
        ok(f"ide: panel move {desk}.graph-panel {desk}.graph-panel bottom"),
        ok(f"ide: panel hide {desk}.graph2-panel"),
        ok(f"ide: panel show {desk}.graph2-panel"),
        ok(f"ide: panel close {desk}.graph2-panel"),
        # The manifest's own editor torn out of the stack goes into a panel named for its
        # kind, editor2, not for its find bar, editor-find.
        ok(f"ide: param set {desk}.stack.switch shown first"),
        ok(f"ide: panel move {desk}.editor-panel {desk}.editor-panel bottom"),
        ok(f"ide: panel hide {desk}.editor2-panel"),
        ok(f"close {at(e.copy, 'probe', 'Probe.comp')}",
           f"close {at(e.copy, 'wave', 'Wave.comp')}"),
        ok("zoom in", "zoom out", "zoom reset"),
        ok("mode toggle"),
        ok("mode edit"),
        ok("mode perform"),
        ok("mode edit"),
        ok("arrange"),
        ok("view list"),
        ok("view save"),
    ]
    every.append(e)

    # life: a project named wrong, renamed; a node name with _, and one misspelled; the
    # copy saved as another project, which goes again.
    e = Example("life")
    e.steps = [
        ok(f"view new {COPY}lif"),
        ok(f"view rename {e.copy}"),
        ok(f"copy {at(e.name, 'contracts')}/ {at(e.copy, 'contracts')}/",
           f"copy {at(e.name, 'shared')}/ {at(e.copy, 'shared')}/"),
        no(f"new {at(e.copy, 'contracts')}/", "is there already"),
        *made(e.name, "seed-cells"),
        ok(f"copy {at(e.name, 'engine')}/ {at(e.copy, 'enigne')}/"),
        ok(f"rename {at(e.copy, 'enigne')}/ {at(e.copy, 'engine')}/"),
        ok(f"copy {at(e.name, 'cells')}/ {at(e.copy, 'cells')}/"),
        ok("node set seed-cells invocations=98304 param=alive_percent=30 param=seed=1",
           "node set engine invocations=98304 param=face_side=128 "
           "param=frames_per_generation=3",
           "node set cells vertex_count=30 instance_count=cells"),
        ok("recipe drop camera camera", "param set camera eye 0,0,-3"),
        ok(f"copy {at(e.name, 'sphere')}/ {at(e.copy, 'sphere')}/"),
        ok("node set sphere vertex_count=36864"),
        ok(f"copy {at(e.name, 'lamp')}/ {at(e.copy, 'lamp')}/",
           "node set lamp invocations=1 param=color=1.25,1.03,0.75 "
           "param=front=0.36,0.18,0.075 param=high=0.15 param=breath=0.5 "
           "param=frames_per_loop=360"),
        ok(f"copy {at(e.name, 'sky')}/ {at(e.copy, 'sky')}/",
           "node set sky vertex_count=3"),
        ok("connect seeded seed-cells.seeded engine.seeded"),
        ok("connect cells engine.cells cells.cells"),
        ok("connect camera camera.camera engine.camera cells.camera sphere.camera "
           "sky.camera"),
        ok("connect light lamp.light sphere.light cells.light sky.light"),
        ok("view save"),
        ok(f"view save as {COPY}life-two"),
        ok(f"view load {e.copy}"),
        gone(f"{COPY}life-two"),
        ok(f"view switch {e.copy}"),
    ]
    every.append(e)

    # ray-cubes: the long chain rebuilt by hand, as a beta user rebuilds it from the
    # example: node by node in its order, some started by new, the rest copied,
    # the bounces as groups, the later ones copied a node at a time from the copy's own
    # first; then every connection in order. On the way the mistakes such a chain invites:
    # a path misspelled, a node copied under a wrong name and renamed, words mistyped or
    # cleared, a count no multiple of the workgroup, a group copied onto one there already,
    # a command sent before its node, a port joined twice, a connection made with too few
    # readers and made again with all, a misspelled port let go of and made again. A node
    # binds only once built, so a mistake its binding finds waits for the build to settle.
    # Its words and wires come from the example's manifest, so the steps follow its edits.
    e = Example("ray-cubes")
    nodes, connections = manifest_of(e.name)
    words = {name: " ".join(said) for name, said in nodes}
    ends = {said[0]: " ".join(said[1:]) for said in connections}

    def copied(node: str, into: str | None = None, source: str = e.name) -> str:
        path = node.replace(".", "/")
        return f"copy {at(source, path)}/ {at(e.copy, into or path)}/"

    def wired(name: str) -> Step:
        return ok(f"connect {name} {ends[name]}")

    def later_bounce(bounce: str) -> list[Step]:
        return [ok(f"new {at(e.copy, bounce)}/"),
                no(f"copy {at(e.copy, 'bounce1')}/ {at(e.copy, bounce)}/",
                   "is there already"),
                *(ok(copied(f"bounce1.{node}", f"{bounce}/{node}", e.copy),
                     f"node set {bounce}.{node} {words[f'{bounce}.{node}']}")
                  for node in ("trace", "shadow", "shade", "reflect"))]

    params = " ".join(word for word in words["lamp"].split() if word.startswith("param="))
    # The camera is the library's part, dropped, then given the example's params.
    camera = " ".join(word for word in words["camera"].split() if word.startswith("param="))
    e.steps = [
        ok(f"view new {e.copy}"),
        no(f"copy {at(e.name, 'contract')}/ {at(e.copy, 'contracts')}/", "contract"),
        ok(f"copy {at(e.name, 'contracts')}/ {at(e.copy, 'contracts')}/",
           f"copy {at(e.name, 'shared')}/ {at(e.copy, 'shared')}/"),
        ok("recipe drop camera camera"),
        settled(f"node set camera {camera.replace('lens=2.6', 'lens=wide')}", refused="wide"),
        ok(f"node set camera {camera}"),
        ok(copied("lamp", "lmap")),
        ok(f"rename {at(e.copy, 'lmap')}/ {at(e.copy, 'lamp')}/"),
        settled(f"node set lamp invocations= {params}", refused="invocations"),
        ok(f"node set lamp {words['lamp']}"),
        ok(copied("water"), f"node set water {words['water']}"),
        ok(copied("rings")),
        settled(f"node set rings {words['rings'].replace('invocations=32', 'invocations=30')}",
                refused="local_size_x"),
        ok(f"node set rings {words['rings']}"),
        *made(e.name, "spin"),
        ok(f"node set spin {words['spin']}"),
        ok(copied("place")),
        settled(f"node set place {words['place']} param=cubes=32", refused="cubes"),
        ok(f"node set place {words['place']} param="),
        ok(copied("rays")),
        settled(f"node set rays {words['rays'].replace('1920,1080', '1920x1080')}",
                refused="1920x1080"),
        ok(f"node set rays {words['rays']}"),
        no(f"new {at(e.copy, 'bounce.1')}/", "a node's name holds"),
        ok(f"new {at(e.copy, 'bounce1')}/"),
        *made(e.name, "bounce1.trace"),
        ok(f"node set bounce1.trace {words['bounce1.trace']} param="),
        ok(copied("bounce1.shadow"), f"node set bounce1.shadow {words['bounce1.shadow']}"),
        ok(copied("bounce1.shade")),
        # mist left out, which warns and reads 0 once the node has no error
        settled("node set bounce1.shade invocations=2073600 param=ambient=0.02"),
        ok(f"node set bounce1.shade {words['bounce1.shade']}"),
        ok(copied("bounce1.reflect"), f"node set bounce1.reflect {words['bounce1.reflect']}"),
        *later_bounce("bounce2"),
        *later_bounce("bounce3"),
        ok(copied("sky"), f"node set sky {words['sky']}"),
        ok(copied("smooth"), f"node set smooth {words['smooth']}"),
        ok(copied("tone"), f"node set tone {words['tone']}"),
        ok(copied("screen")),
        settled("node set screen invocations=3", refused="vertex_count"),
        ok(f"node set screen invocations= {words['screen']}"),
        no("meter read", "unknown command meter"),
        ok(copied("meter"), f"node set meter {words['meter']}"),
        wired("camera"),
        ok("connect light lamp.light bounce1.shadow.light bounce1.shade.light"),
        no("connect light2 lamp.light bounce2.shadow.light", "joins two connections"),
        ok("disconnect light"),
        *(wired(name) for name in ("light", "water", "rest", "scene")),
        no(f"connect instances {ends['instances'].replace('place.instances', 'place.instance', 1)}",
           "place.instance names no port"),
        *(wired(name) for name in ("instances", "count", "primary", "dark")),
        no(f"connect hits1 {ends['hits1'].replace('bounce1.reflect.hits', 'bounce1.reflect.rays')}",
           "joins two connections"),
        *(wired(name) for name in [name for name, *_ in connections]
          [[name for name, *_ in connections].index("hits1"):
           [name for name, *_ in connections].index("final")]),
        ok("connect final sky.after smooth.before"),
        ok("disconnect final"),
        *(wired(name) for name in ("final", "smoothed", "picture")),
        ok("view save"),
        settled("meter read"),
    ]
    every.append(e)

    # A project to try the library's lines in: a recipe dropped, synced, renamed; a file
    # added beside what it copied, or one of those taken, is a change a sync refuses; then
    # the node removed, folder and all.
    e = Example("scratch", compared=False)
    shot = at(e.copy, "picture")
    e.steps = [
        ok(f"view new {e.copy}"),
        # A path typed counts from the folder the prompt shows, the project's, in either
        # terminal: a file made there, or the line removing it is refused, and a folder
        # made there, which is a node, or remove is refused.
        ok("new typed.txt"),
        ok(f"remove {at(e.copy, 'typed.txt')}"),
        typed("new typed/"),
        ok("remove typed/"),
        # A node of nodes, made empty, and inside it a C++ node and a draw, each file the
        # least that builds and runs, bound once built; then all of it removed with the
        # group.
        ok("new stage/"),
        no("new stage/", "is there already"),
        ok("new stage/source/Source.cpp stage/shape/Shape.vert stage/shape/Shape.frag"),
        settled("remove force stage/"),
        no("recipe drop nothing shot", "no recipe nothing"),
        ok("recipe drop snapshot shot"),
        ok("recipe sync shot"),
        ok(f"rename {at(e.copy, 'shot')}/ {shot}/"),
        ok(f"new {shot}/notes.txt"),
        no("recipe sync picture", "changed since it was dropped"),
        ok(f"rename {shot}/notes.txt {shot}/readme.txt"),
        ok(f"remove {shot}/readme.txt"),
        ok("recipe sync picture"),
        ok(f"remove {shot}/Snapshot.comp"),
        no("recipe sync picture", "changed since it was dropped"),
        ok(f"remove force {shot}/"),
        gone(e.copy),
    ]
    every.append(e)

    # stages: a node for each set of a draw's five stages, its files new's starts, made by
    # a line a node: each of the four whole draws draws its picture into a
    # snapshot, and every other set warns naming the files new writes to make it whole
    # (stages_checked); none is refused.
    e = Example("stages", compared=False)
    sets = ["".join(letters) for count in range(1, len(STAGES) + 1)
            for letters in itertools.combinations(STAGES, count)]
    shots = {name: scratch / f"stages-{name}.png" for name in sets if not lacking(name)}
    e.steps = [
        ok(f"view new {e.copy}"),
        ok(*("new " + " ".join(at(e.copy, name, name.capitalize() + STAGES[letter])
                               for letter in name) for name in sets)),
        ok("recipe drop snapshot shot"),
        *(settled(*(["disconnect stage"] if number else []),
                  f"connect stage {name}.pixel shot.picture",
                  f"param set shot file {shot}")
          for number, (name, shot) in enumerate(shots.items())),
    ]
    e.check = lambda example, run, found: stages_checked(example, run, found, shots)
    every.append(e)

    # declare: params and ports added to nodes by lines, in this order:
    # - param declare into a .frag, set in the same frame, as a script would;
    #   then into the .vert beside it, which takes the .frag's fields first, as both
    #   hold one pass block;
    # - an Image and a buffer a .comp writes, then connect declare reading each, typed
    #   too, as a connect of a port not declared yet names it;
    # - the lines a shader may not take refused, one whose connect is refused writing
    #   nothing; the menus, which list a draw no Image and a .comp none of its own ports;
    # - the stages a lone .tesc lacks, as its node's menu offers them, a press each, never
    #   a .geom; new with no path, typed inside a lone .frag's node, writing its .vert;
    # - into C++: a param, set in the frame its line runs, and an output of a contract
    #   copied in, in a .cpp alone; a value and a readback of its node's shaders' fields,
    #   typed and by the menu, which lists only those nothing fills; the .cpp made a line
    #   after its .comp, so the two come apart (joined makes them in one line); an input
    #   of the output, then connected; and the lines a .cpp may not take refused.
    e = Example("declare", compared=False)
    vert, frag = at(e.copy, "n", "N.vert"), at(e.copy, "n", "N.frag")
    writer, reader = at(e.copy, "a", "A.comp"), at(e.copy, "b", "B.comp")
    lone = at(e.copy, "lone", "L.frag")
    alone, beside = at(e.copy, "w", "W.cpp"), at(e.copy, "r", "R.cpp")
    shaded = at(e.copy, "r", "R.comp")
    enter = ok("input key down enter", "input key up enter")
    e.steps = [
        ok(f"view new {e.copy}"),
        ok(f"new {vert} {frag} {writer} {reader} {lone}"),
        settled(f"param declare {frag} float tint", "param set n tint 0.5"),
        ok(f"param declare {vert} float scale", "param set n scale 1"),
        no(f"param declare {frag} float tint", "holds tint already"),
        no(f"param declare {frag} Image canvas", "is no type"),
        no(f"param declare {frag} float gl_x", "no name a field takes"),
        no(f"param declare {lone} float x", "only draw stage"),
        no(f"param declare {at(e.copy, 'view.vlp')} float x", "is no shader"),
        ok(f"remove force {at(e.copy, 'lone')}/"),
        settled(f"param declare {writer} Image canvas",
                f"param declare {writer} FloatsOut results"),
        settled("connect a.canvas n.picture",
                refused="connect declare a.canvas n/N.frag picture declares it"),
        ok(f"connect declare a.canvas {frag} picture"),
        no(f"connect declare n.tint {reader} x", "no image or buffer"),
        typed(f"connect declare a.results {reader} values"),
        no(f"connect declare n.pixel {writer} back", "would close a cycle"),
        settled(f"menu file for {vert}"),
        no("menu press file param declare Image", "no word the menu lists"),
        ok("menu point file param declare"),
        ok("menu press file param declare vec2"),
        ok("input text offset"),
        enter,
        settled(f"menu file for {reader}"),
        no("menu press file connect declare b.values", "no word the menu lists"),
        ok("menu press file connect declare a.canvas"),
        ok("input text seen"),
        enter,
        settled("param set n offset 0,0"),
        ok(f"new {at(e.copy, 't', 'T.tesc')}"),
        *(step for stage in ("T.vert", "T.tese", "T.frag")
          for step in (settled("menu node for t"),
                       no("menu press node new T.geom", "no word the menu lists"),
                       ok(f"menu press node new {stage}"))),
        settled("menu node for t"),
        no("menu press node new T.frag", "it lists none"),
        ok("menu"),
        ok(f"new {at(e.copy, 'u', 'U.frag')}"),
        typed("cd u"),
        typed("new"),
        typed("cd .."),
        ok(f"copy {at('triangle-files', 'contracts', 'Corner.h')} "
           f"{at(e.copy, 'contracts', 'Corner.h')}"),
        ok(f"new {alone} {shaded}"),
        ok(f"new {beside}"),
        settled(f"param declare {shaded} float phase",
                f"param declare {shaded} FloatsOut results"),
        ok(f"param declare {alone} float speed", "param set w speed 0.5"),
        ok(f"param declare {alone} Corner corner"),
        no(f"param declare {alone} float speed", "holds a member _speed already"),
        no(f"param declare {alone} Image x", "is no type"),
        no(f"param declare {alone} phase", "is no field of the shaders of w"),
        no(f"param declare {shaded} float", "takes a type and a name"),
        ok(f"param declare {beside} phase"),
        no(f"param declare {beside} phase", "names it already"),
        settled(f"menu file for {beside}"),
        no("menu press file param declare phase", "no word the menu lists"),
        ok("menu press file param declare results"),
        settled("connect w.corner r.corner",
                refused="connect declare w.corner r/R.cpp corner declares it"),
        no(f"connect declare a.canvas {beside} x", "a shader reads, not C++"),
        ok(f"connect declare w.corner {beside} corner"),
        ok("view save"),
    ]
    e.check = declare_checked
    every.append(e)

    # joined: a .cpp and a .comp made in one line come joined, the compute reading the
    # C++'s value and handing its results back, and a .cpp and a draw in the same line,
    # the draw swaying by the value; the draw drawn into a snapshot.
    e = Example("joined", compared=False)
    shot = scratch / "joined.png"
    e.steps = [
        ok(f"view new {e.copy}"),
        ok("new " + " ".join(at(e.copy, name) for name in JOINED)),
        ok("recipe drop snapshot shot"),
        settled("connect sway.pixel shot.picture", f"param set shot file {shot}"),
    ]
    e.check = lambda example, run, found, shot=shot: joined_checked(example, run, found,
                                                                    shot)
    every.append(e)

    # surprises: what a person does that the lines before did not see coming. A view hosted
    # from a folder inside another, which holds it, so that folder stays while it runs. The
    # editor holding the manifest as new saves it, which it shows as saved. The editor
    # holding a file, typed into, as a line renames its node, renames it, or moves the
    # project, where its tab follows it, so write saves it there; one another program
    # changes, which it shows as changed, or typed into, keeps for write force, as write
    # must not write over it; one deleted, whose tab closes, or with changes keeps them for
    # write force. A count past the largest is named so, and a script sourcing itself is
    # refused. No line asks for a count the GPU cannot hold: vulpen refuses one before it
    # makes a buffer, but that is tested on lavapipe alone, under a memory cap, as a GPU's
    # driver may take what it hands out from the machine's own memory.
    e = Example("surprises", compared=False)
    spin, turn = at(e.copy, "spin", "Spin.comp"), at(e.copy, "turn", "Turn.comp")
    notes = at(e.copy, "notes.txt")
    # A line typed at a file's start, on a line of its own, so the code after it stays.
    typing = ["input text // typed", "input key down enter", "input key up enter"]
    loop = scratch / "loop.txt"
    loop.write_text(f"source {loop}\n")
    nest = at(f"{COPY}nest")
    e.steps = [
        ok(f"new {nest}/"),
        ok(f"view add re-nest-inner {nest}/inner/view.vlp", "re-nest-inner: view save"),
        no(f"remove force {nest}/", "view re-nest-inner's folder"),
        no(f"rename {nest}/ {at(f'{COPY}nested')}/", "view re-nest-inner's folder"),
        ok("view close re-nest-inner", f"remove force {nest}/"),
        no("view remove re-nest", "no project is named re-nest"),
        no("view remove ../src", "view remove takes no path"),
        ok(f"view new {e.copy}"),
        ok("open"),
        ok("new spin/Spin.comp spin/Spin.cpp turn/Turn.comp turn/Turn.cpp"),
        ok("jump spin", "jump turn"),
        ok("close"),
        ok(f"open {spin}"),
        ok("ide: panel focus editor"),
        ok(*typing),
        ok(f"rename {at(e.copy, 'spin')}/ {at(e.copy, 'swirl')}/"),
        ok("write"),
        ok("close"),
        ok(f"open {turn}"),
        ok("ide: panel focus editor"),
        ok(*typing),
        ok(f"rename {turn} {at(e.copy, 'turn', 'Twist.comp')}"),
        ok("write"),
        ok("close"),
        ok(f"open {at(e.copy, 'turn', 'Turn.cpp')}"),
        Step([], elsewhere=at(e.copy, "turn", "Turn.cpp")),
        ok("write"),
        ok("ide: panel focus editor"),
        ok(*typing),
        Step([], elsewhere=at(e.copy, "turn", "Turn.cpp")),
        no("write", "changed on disk since it was read"),
        ok("close force"),
        ok(f"open {at(e.copy, 'swirl', 'Spin.cpp')}"),
        ok("ide: panel focus editor"),
        ok(*typing),
        ok(f"view rename {e.copy}-moved"),
        ok("write"),
        ok("close"),
        ok(f"view rename {e.copy}"),
        ok(f"new {notes}", f"open {notes}"),
        ok(f"remove {notes}"),
        no(f"close {notes}", "is not open in an editor"),
        ok(f"new {notes}", f"open {notes}"),
        ok("ide: panel focus editor"),
        ok("input text typed"),
        ok(f"remove {notes}"),
        no("write", "is gone since it was read"),
        ok("write force", "close"),
        ok(f"remove {notes}"),
        no("node set swirl invocations=99999999999", "more than the largest count"),
        no(f"source {loop}", "would never end"),
        ok("  ls  "),
        gone(e.copy),
    ]
    every.append(e)
    return every


def comparable(manifest: Path) -> list[str]:
    """A manifest's lines as they mean: no comments or blank lines, one blank round =."""
    lines = []
    for line in manifest.read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            key, eq, value = line.partition("=")
            lines.append(f"{key.strip()} = {value.strip()}" if eq else line)
    return lines


def held(folder: Path) -> dict[str, bytes]:
    """A project's files but its manifest and what .vulpen/ keeps of a run."""
    return {path.relative_to(folder).as_posix(): path.read_bytes()
            for path in sorted(folder.rglob("*"))
            if path.is_file() and ".vulpen" not in path.parts and path.name != "view.vlp"}


@dataclass
class Finding:
    example: str
    what: str
    said: list[str]


# A problem a view's node meets as it binds names where its words come from, the view's
# manifest or a sourced file's line, and the node; a line's refusal names neither.
BOUND = re.compile(r"\{!!!\} \S+ node \S+: ")
WARNING = "{ ! }"
# A node's warning as it binds, as a Texture nothing fills yet, says what a copy half made
# lacks, as its errors do: judged once the copy is whole and loads again.
BOUND_WARNING = re.compile(r"\{ ! \} \S+ node \S+: ")
STARTED = "a file changed; building"
# A live build builds each view vulpen hosts by itself, naming those that failed.
FAILED = re.compile(r"live: the build of .+ failed")
TAGGED = re.compile(r"\{[^}]*\}")
# What a compiler, make or cmake says of a file a line removed or renamed while the build
# read it: the build failed on the lines, not on the code (the report's open call on what
# the live build builds).
VANISHED = re.compile(r"No such file|unable to open input file|No rule to make target"
                      r"|Cannot find source file")
# The head of an error cmake names over the lines under it, which hold its words.
CMAKE_HEAD = re.compile(r"^CMake Error at .*:$")
# What vulpen says once the modules were built against other engine headers than its own:
# none swaps in, so the run would only wait for builds that never take.
STALE = re.compile(r"built against other engine headers|cannot load into this vulpen")


class Ended(Exception):
    """vulpen ended, or stopped answering, before the run was done."""


class Run:
    """The cli hosting the ide, at the debug level, so the live build says when it starts,
    its output in a file read as it grows. What it says that no line asked for, a warning,
    a build failing on code, a validation message or a sanitizer report, gathers in
    problems."""

    def __init__(self, binary: Path, said: Path, scratch: Path):
        self.said, self.scratch, self.read = said, scratch, 0
        self.barriers = 0
        self.building = False
        self.last = ""  # the line sent last, which a run that ends names
        self.begun = 0  # where in said the example replayed now began
        self.problems: list[tuple[str, list[str]]] = []
        (scratch / "setup.txt").write_text(SETUP)
        env = {key: value for key, value in os.environ.items()
               if key not in ("DISPLAY", "WAYLAND_DISPLAY")}
        self.out = said.open("w")
        self.vulpen = subprocess.Popen(
            [binary, "src/runtime/recipes/vulpen/cli/view.vlp", "--fps", "0", "--size",
             "1280x720", "--log", "debug", "--source", scratch / "setup.txt"],
            cwd=ROOT, env=env, text=True, stdin=subprocess.PIPE, stdout=self.out,
            stderr=subprocess.STDOUT)

    def frames(self, count: int) -> None:
        for _ in range(count):
            self.barriers += 1
            mark = self.scratch / f"frame-{self.barriers}"
            self.vulpen.stdin.write(f"log save {mark}\n")
            self.vulpen.stdin.flush()
            deadline = time.monotonic() + TIMEOUT_S
            while not mark.exists():
                if self.vulpen.poll() is not None:
                    raise Ended(f"vulpen ended, exit {self.vulpen.returncode}, after "
                                f"{self.last!r}")
                if time.monotonic() > deadline:
                    self.vulpen.kill()
                    self.vulpen.wait()
                    raise Ended(f"vulpen stopped answering after {self.last!r}")
                time.sleep(POLL_S)
            mark.unlink()

    def new(self) -> list[str]:
        """What it said since this was last asked, following the live build as it goes."""
        with self.said.open(errors="replace") as said:
            said.seek(self.read)
            text = said.read()
            self.read = said.tell()
        lines = text.splitlines()
        for at, line in enumerate(lines):
            if STALE.search(line):
                raise Ended(f"the binary is older than the tree's engine headers, so no "
                            f"module it builds loads: build vulpen first ({line.strip()})")
            if STARTED in line:
                self.building = True
            elif "built in" in line or FAILED.search(line):
                self.building = False
            if FAILED.search(line):
                self.failed(lines[at + 1:])
            elif WARNING in line and not BOUND_WARNING.search(line):
                self.problems.append(("a warning", [line.strip()]))
            elif PROBLEM.search(line):
                self.problems.append(("a validation message or sanitizer report",
                                      [line.strip()]))
        return lines

    def failed(self, after: list[str]) -> None:
        """A live build that failed, by what the compilers said, which follows untagged.
        One that says a file is gone, and names no error beside that, failed on the lines
        that moved the file: a compiler says it in an error of its own, make in a line
        that is none, and cmake under an error's head."""
        said = []
        for line in after:
            if TAGGED.search(line):
                break
            said.append(line.strip())
        errors = [line for line in said if "error" in line.lower() and "***" not in line
                  and not CMAKE_HEAD.search(line)]
        vanished = any(VANISHED.search(line) for line in said)
        if not vanished or not all(VANISHED.search(line) for line in errors):
            self.problems.append(("the live build failed", errors[:8] or said[-8:]))

    def send(self, step: Step) -> list[str]:
        if step.settled and not self.idle():
            self.problems.append(("the live build never went idle", []))
        if step.elsewhere:
            with (ROOT / step.elsewhere).open("a") as file:
                file.write("// changed by another program\n")
            self.last = f"a change to {step.elsewhere} from outside"
        if step.lines:
            self.last = step.lines[-1]
        if step.ide:
            # The docking part hands the focus on by a line, which the keys part takes a
            # frame after that.
            for line, frames in (("ide: panel focus terminal", 2),
                                 (f"input text {step.lines[0]}", 1),
                                 ("input key down enter", 1), ("input key up enter", 1)):
                self.vulpen.stdin.write(line + "\n")
                self.frames(frames)
        else:
            self.vulpen.stdin.write("".join(line + "\n" for line in step.lines))
        self.frames(FRAMES_A_LINE)
        return self.new()

    def idle(self) -> bool:
        """Until the live build saw every file the lines changed and built them: two windows
        of frames running with no build; whether that came before the last round."""
        quiet = 0
        for _ in range(SETTLE_ROUNDS):
            time.sleep(SETTLE_S)
            self.frames(SETTLE_FRAMES)
            self.new()
            quiet = 0 if self.building else quiet + 1
            if quiet == 2:
                return True
        return False

    # quit, as a person ends the run, which refuses while a node holds work, then quit
    # force.
    def end(self) -> int:
        self.vulpen.stdin.write("quit\n")
        self.vulpen.stdin.flush()
        try:
            code = self.vulpen.wait(QUIT_S)
        except subprocess.TimeoutExpired:
            self.vulpen.stdin.write("quit force\n")
            self.vulpen.stdin.close()
            code = self.vulpen.wait(TIMEOUT_S)
        self.out.close()
        return code


def refusals(lines: list[str]) -> list[str]:
    """The refusals of the lines run: problems no binding node met. A live build's
    failure is none of them: it ends when it ends, beside whatever line came last, and
    Run.failed judges it by what the compilers said, so one that lost a file a line
    removed is no refusal of the line after it."""
    return [line.strip() for line in lines
            if ERROR in line and not BOUND.search(line) and not FAILED.search(line)]


def bound(lines: list[str], view: str) -> list[str]:
    """The problems a view's nodes met as they bound, errors and warnings, each once."""
    found = []
    for line in lines:
        mark = ERROR if ERROR in line else WARNING if WARNING in line else None
        if mark and f"{view}/view.vlp" in line:
            problem = line[line.index(mark):].strip()
            if problem not in found:
                found.append(problem)
    return found


def kept() -> dict[Path, bytes]:
    """What the parts keep beside the views in .vulpen/, which a run rewrites as panels
    move and the graph zooms, but the copies': put back after the run, so it leaves a
    person's ide and graphs as they were."""
    folders = [ROOT / ".vulpen", *ROOT.glob("src/**/.vulpen"), *PROJECTS.glob("*/.vulpen"),
               *PROJECTS.glob("*/*/.vulpen")]
    return {path: path.read_bytes() for folder in folders if folder.is_dir()
            and not folder.parent.name.startswith(COPY)
            for path in folder.iterdir() if path.is_file()}


def put_back(before: dict[Path, bytes]) -> None:
    for path, data in kept().items():
        if path not in before:
            path.unlink()
            if not any(path.parent.iterdir()):
                path.parent.rmdir()
        elif data != before[path]:
            path.write_bytes(before[path])
    for path, data in before.items():
        if not path.exists():
            # Its folder too, as a run may clear a .vulpen/ inside another's.
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)


def forget(binary: Path, name: str) -> None:
    """A copy left by a run before, and what its build left, so this run builds anew."""
    for folder in (PROJECTS / name, binary.parent / "views" / name):
        shutil.rmtree(folder, ignore_errors=True)


# Once built, the copy is closed and loaded again from what view save wrote, as a person
# loads it another day: what its nodes meet as they bind then is what stays.
def check(example: Example, run: Run, findings: list[Finding]) -> None:
    if not example.compared:
        return
    if not run.idle():
        findings.append(Finding(example.name, "the live build never went idle", []))
    said = run.send(ok(f"view close {example.copy}"))
    said += run.send(ok(f"view load {example.copy}"))
    run.frames(SETTLE_FRAMES)
    if problems := bound(said + run.new(), example.copy):
        findings.append(Finding(example.name, "problems as the saved copy loads", problems))
    original, copy = folder_of(example.name), PROJECTS / example.copy
    if not (copy / "view.vlp").exists():
        findings.append(Finding(example.name, "no manifest saved", []))
        return
    if comparable(original / "view.vlp") != comparable(copy / "view.vlp"):
        findings.append(Finding(example.name, "manifest differs",
                                ["example:", *comparable(original / "view.vlp"),
                                 "copy:", *comparable(copy / "view.vlp")]))
    want, have = held(original), held(copy)
    if want != have:
        findings.append(Finding(example.name, "files differ", sorted(
            [f"missing {name}" for name in want.keys() - have.keys()] +
            [f"extra {name}" for name in have.keys() - want.keys()] +
            [f"changed {name}" for name in want.keys() & have.keys()
             if want[name] != have[name]])))


def judge(example: str, step: Step, said: list[str], findings: list[Finding]) -> None:
    """Whether the step's lines ran, none refused, or were refused, by a line or by a node
    as it binds, naming the words the step gives."""
    if step.refused is None:
        if errors := refusals(said):
            findings.append(Finding(example, f"refused: {' | '.join(step.lines)}", errors))
    elif not any(step.refused in line for line in said if ERROR in line):
        findings.append(Finding(example, f"not refused for {step.refused!r}: "
                                f"{step.lines[0]}", refusals(said)))


def gathered(example: str, run: Run, findings: list[Finding]) -> None:
    """What vulpen said since that no line asked for, after the line sent last."""
    findings.extend(Finding(example, f"{what}, after {run.last!r}", said)
                    for what, said in run.problems)
    run.problems.clear()


def unmeant(code: int | None, said: Path, sent: list[Step]) -> str | None:
    """Why the run ended otherwise than the lines sent meant, or None: it ends with 0, or
    with 1 for a line a step sent to be refused, a script's mistake, which the run's last
    line names, the first piped line refused, as the view it was sent to fills it in."""
    if code in (None, 0):
        return None
    ends = "{!!!} the run ends "
    why = next((ends.removeprefix("{!!!} ") + line.split(ends, 1)[1].strip() for line in
                reversed(said.read_text(errors="replace").splitlines()) if ends in line), "")
    refused = why.removeprefix("the run ends with 1: a piped line was refused: ")
    meant = [line for step in sent if step.refused and not step.ide for line in step.lines]
    if code == 1 and refused != why and any(refused.endswith(line) for line in meant):
        return None
    return f"vulpen said {why!r}" if why else f"vulpen ended with exit {code}, unsaid"


def last_said(said: Path) -> list[str]:
    """What vulpen said last, but the frames' barriers and the memory it made, as a run
    that ends or hangs says why there."""
    lines = [line.rstrip() for line in said.read_text(errors="replace").splitlines()
             if "log save" not in line and "saved the session to" not in line
             and "{mem}" not in line]
    return lines[-TAIL_LINES:]


def running() -> list[str]:
    """The vulpen runs of this tree's builds, by their process and program: Linux names
    each process's program in /proc, and elsewhere none is found."""
    found = []
    for program in Path("/proc").glob("[0-9]*/exe"):
        try:
            path = Path(os.readlink(program).removesuffix(" (deleted)"))
        except OSError:  # another person's, or one that ended
            continue
        if path.name == "vulpen" and ROOT / "out" in path.parents:
            found.append(f"process {program.parent.name}: {path}")
    return found


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("binary", type=Path)
    parser.add_argument("--only", help="the examples to make again, by name, comma-separated")
    parser.add_argument("--keep", action="store_true", help="keep the copies after the run")
    parser.add_argument("--said", type=Path, help="where to keep what the run printed")
    arguments = parser.parse_args()
    binary = arguments.binary.resolve()
    if others := running():
        sys.exit("another vulpen of this tree runs, which builds into out/ and writes the "
                 ".vulpen/ folders too; quit it first:\n" + "\n".join(others))
    said = (arguments.said or binary.parent / "examples-replay.log").resolve()
    findings: list[Finding] = []
    sent, code, at = 0, None, "start"
    with tempfile.TemporaryDirectory() as scratch:
        chosen = examples(Path(scratch))
        if arguments.only:
            names = arguments.only.split(",")
            chosen = [example for example in chosen if example.name in names]
        others = [f"{COPY}lif", f"{COPY}life-two", f"{COPY}wave-two", f"{COPY}nest",
                  f"{COPY}surprises-moved"]
        for name in [example.copy for example in chosen] + others:
            forget(binary, name)
        before = kept()
        for path in (path for path in before if path.name in SESSION_FILES):
            path.unlink(missing_ok=True)
        try:
            run = Run(binary, said, Path(scratch))
            run.frames(FRAMES_A_LINE)
            for step in (ok("help"), ok("recipe list"), ok('complete node ""')):
                run.send(step)
            for example in chosen:
                at = example.name
                print(f"{example.name}: {len(example.steps)} steps", flush=True)
                run.begun = run.read
                for step in example.steps:
                    sent += len(step.lines)
                    judge(example.name, step, run.send(step), findings)
                    gathered(example.name, run, findings)
                (example.check or check)(example, run, findings)
                gathered(example.name, run, findings)
            at = "end"
            if not arguments.keep:
                for example in filter(lambda example: example.compared, chosen):
                    run.send(gone(example.copy))
            gathered(at, run, findings)
            code = run.end()
            if why := unmeant(code, said, [step for example in chosen
                                           for step in example.steps]):
                findings.append(Finding(at, why, last_said(said)))
        except Ended as ended:
            findings.append(Finding(at, str(ended), last_said(said)))
        finally:
            put_back(before)
    print(f"{len(chosen)} examples, {sent} lines, {len(findings)} findings, exit {code}")
    for finding in findings:
        print(f"\n{finding.example}: {finding.what}")
        for line in finding.said:
            print(f"    {line}")
    if findings:
        print(f"\nwhat vulpen said is in {said}")
    sys.exit(1 if findings else 0)


if __name__ == "__main__":
    main()
