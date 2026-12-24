#!/usr/bin/env python3
"""Take the README's pictures of the ide into docs/images/, as commands replayed headless.

Every build runs it after the link, as it runs fetch-statistics.py; a release build passes
its binary, so the pictures show the code as it ships, and a debug build passes none and
takes none. Each run is the cli hosting the ide with no window (V07), at a window size and
in a theme of its own, from a copy of the repository, so no person's .vulpen/ arrangement
shows and nothing the run saves reaches the tree. Each scene is lines a person could type
(V06), sent on standard input; then the snapshot part saves the ide's window as a PNG. An
animation joins pictures a run took into one animated PNG, and a row sets pictures side by
side in one PNG. A picture is written only when its bytes changed. The build runs it on
the driver its tests take, where it names one, so every machine takes the same bytes; run
by hand, it takes the caller's (VK_DRIVER_FILES). A row's bytes follow zlib's too, which
compresses it: a machine whose zlib packs otherwise, as zlib-ng does, writes them anew.

With --hero-avif, run by hand, it records the hero's animation instead: the hero scene
with the cubes turning, frame by frame, encoded by ffmpeg into docs/images/hero.avif. With
--by-hand, it takes instead the pictures no build takes, whose bytes differ from run to
run, as what each node costs; run it on lavapipe (VK_DRIVER_FILES), as the build would.

Usage: python3 src/tools/update-readme-images.py [--binary PATH [--hero-avif | --by-hand]]
"""
import argparse
import itertools
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
IMAGES = ROOT / "docs" / "images"
NAME = "Vulpen"  # the copy's folder, named as the repository is, which the graph shows
# The theme the ide's palette reads, in the copy; a run's own theme goes over it.
THEME = Path("src/runtime/recipes/vulpen/library/parts/palette/theme.ini")
TIMEOUT_S = 120     # for a line, a picture, or the run's end
POLL_S = 0.01
FRAMES_A_LINE = 3   # at least, from one line of a scene to the next
# From a scene's last line to its picture: the relations part reads 64 KB a frame, so the
# repository's top takes about 160 to show its curves.
SETTLE_FRAMES = 300
ERROR = "{!!!}"
# Before the first frame, from the folder holding the copy, so the ide draws into the
# snapshot's picture from its first and never opens a window.
SETUP = f"""view add ide {NAME}/src/runtime/recipes/vulpen/ide/view.vlp
node add cli.snapshot recipe=snapshot param=wait={SETTLE_FRAMES}
connect snapshot ide: cli.snapshot.picture
"""
PNG = b"\x89PNG\r\n\x1a\n"


@dataclass(frozen=True)
class Run:
    """A run of the cli hosting the ide: the window's size, of which the snapshot part reads
    1920 by 1080 pixels at most in all, so 1440 by 1440 or 2400 by 860 too; a theme.ini in
    place of the palette's; files written into the copy before it starts, by their paths
    from its top, as a graph.ini placing a view's boxes by hand, as a drag would; and the
    pictures it takes, by their files' names, in order, each scene's lines from where the
    scene before left the ide. A scene's last lines given as one, a tuple, run in the
    picture's own frame: a key among them is then as many frames before the picture on
    every machine, where lines sent one by one are as many apart as the machine draws
    meanwhile (C01)."""
    scenes: dict[str, list[str | tuple[str, ...]]]
    size: str = "1920x1080"
    theme: Path | None = None  # from ROOT
    files: dict[str, str] = field(default_factory=dict)


@dataclass(frozen=True)
class Animation:
    """Pictures one run took, joined into an animated PNG that loops, each shown delay_ms,
    or each its own of them; they show there alone, as no file of their own."""
    frames: tuple[str, ...]
    delay_ms: int | tuple[int, ...]


@dataclass(frozen=True)
class Row:
    """Pictures of one height, side by side in one PNG, left to right, each cut by as many
    rows at its top and its bottom; they show there alone, as no file of their own."""
    frames: tuple[str, ...]
    top: int = 0
    bottom: int = 0


@dataclass(frozen=True)
class Pictures:
    """What a README shows: the runs that take its pictures, the animations and rows joined
    from them, and the folder all are written into."""
    folder: Path
    runs: tuple[Run, ...]
    animations: dict[str, Animation] = field(default_factory=dict)
    rows: dict[str, Row] = field(default_factory=dict)


def typed(line: str) -> list[str]:
    """A line typed into the ide's terminal, so the terminal shows it as a person's."""
    return [f"input text {line}", "input key down enter", "input key up enter"]


def strokes(text: str) -> list[str]:
    """The text as a hand types it, a character a step. input text joins its words by
    single blanks and drops blanks at either end, so a blank goes in one step with the
    characters on both sides of it."""
    out: list[str] = []
    at = 0
    while at < len(text):
        step = 3 if at + 2 < len(text) and text[at + 1] == " " else 1
        out.append(text[at:at + step])
        at += step
    return out


def graph(folder: str) -> list[str]:
    """A folder of the copy in the graph, as open shows it, by its path from where the
    prompt is, as a path typed counts: the copy's top while no project is current."""
    return [f"open {folder}", "ide: focus"]


def zoom(steps: int) -> list[str]:
    """The text a step larger each, 1.1 times, as control and = draw it."""
    return ["ide: zoom in"] * steps


def zoom_out(steps: int) -> list[str]:
    """The text a step smaller each, as control and - draw it."""
    return ["ide: zoom out"] * steps


# The desks whose panels the scenes arrange: the one the ide adds for the view vulpen
# started with, ray-cubes' once it loads, which shows while it is current, and the ide's
# own once a view switch makes it current.
DESK = "ide.desks.cli"
RAYS = "ide.desks.ray-cubes"
IDE = "ide.desks.ide"


def ratio(split: str, value: float, desk: str = DESK) -> list[str]:
    """The share of a dock its first half takes: dock's the panels over the terminal,
    top's the editor beside the rest, side's the graph over the output panel."""
    return [f"ide: param set {desk}.{split}.split ratio {value}"]


def panels(verb: str, *names: str, desk: str = DESK) -> list[str]:
    """panel hide, show or maximize, which a second maximize gives back, of each panel."""
    return [f"ide: panel {verb} {desk}.{name}-panel" for name in names]


def home(desk: str) -> list[str]:
    """The desk's graph shown from home, as h with the focus on it does: a switch of extras
    keeps the graph where it was, so a level whose boxes were placed fits its area again."""
    return [f"ide: focus {desk}.graph.graph", "input key down h", "input key up h"]


def arrange(graph: str) -> list[str]:
    """The graph's boxes laid out anew, from the graph alone, as its arrange button does: a
    switch of extras keeps every box where it shows, so the boxes left fill the area."""
    return [f"ide: focus {graph}", "ide: arrange"]


def park(_width: int) -> list[str]:
    """The pointer off the window, so no tooltip shows for what it was over: a window 1200
    wide has a project's tab at its menubar's end, which showed its line there."""
    return ["input pointer -5 -5"]


def scroll(x: int, y: int, rows: int, width: int) -> list[str]:
    """The wheel turned over a point of a window width pixels wide: a text scrolls down
    by rows below 0."""
    return [f"input pointer {x} {y}", f"input wheel 0 {rows}", *park(width)]


def fit(x: int, y: int, steps: int, width: int) -> list[str]:
    """The wheel turned away from the graph over a point, so a level shows smaller than
    home shows it.

    The graph draws at the text's zoom, and home zooms out only as far as the level needs
    to fit its area, while zoom in grows the graph about the area's middle once the wheel
    has turned. So a scene that wants the bars' text larger than the level's zooms the text
    out first, where home puts the level in the middle, turns the wheel there, then zooms
    the text in. The bars grow with the text, so the point sits a little off the middle.
    17 steps are the most before the wheel leaves the level."""
    return scroll(x, y, -steps, width)


def pause(lines: int) -> list[str]:
    """Lines that change nothing, a few frames each. A level just shown needs them to lay
    out its boxes, and so its home, before the wheel turns it."""
    return ["ide: focus"] * lines


CLEAR = ["input key down control", "input key down l", "input key up l",
         "input key up control"]
# The ide's own desk, which comes as it is current, its graph given the room and showing
# the inside of the node its nodes are in.
INSIDE_IDE = ["view switch ide", *panels("maximize", "graph", desk=IDE),
              f"ide: param set {IDE}.graph.graph inside ide", "ide: focus"]
# Ray-cubes held still: the cubes, the camera and the lamp each where it is at frame 0,
# however many frames the lines before took, so it draws alike on every run (C01).
HELD = ["param set spin speed 0", "param set camera frames_per_turn 0",
        "param set lamp frames_per_turn 0"]
# Each picture, by its file's name, and the lines that make it, from where the scene
# before left the ide. Whatever turns is held still, and each ends with no focus, so no
# caret blinks: the picture is the same at whatever frame it is taken. No line shows an
# absolute path, which names the copy, a new folder each run. The sizes and the text's
# zoom are for the README's column, about 880 pixels wide, so the text reads there.
# The cover: a node's C++, its class from the top, beside the project's graph and what it
# draws, wide, the tree panel hidden. The text small enough that a narrow editor shows
# the code's width, the graph and the project wider; the wheel over the output panel
# zooms the project in until it fills the panel's width, so no bars show beside it, the
# cubes kept in view. With interact on, the project takes the wheel, so the scene turns
# it off for that, as the button under the panel does, and on again. The editor's wheel
# moves 3 rows a step, so -49.67 steps bring Camera.cpp's class, at row 150, to the top.
WIDE = "2400x860"
HERO_LINES = [*CLEAR, *typed("view load ray-cubes"), *HELD, *typed("open Camera.cpp"),
              *typed("info camera"), *panels("hide", "terminal", "tree", desk=RAYS),
              *ratio("top", 0.4, RAYS), *ratio("side", 0.46, RAYS), *zoom_out(7),
              *fit(1682, 193, 13, 2400), "ide: zoom reset", *zoom(5),
              "ide: param unset ide.panes interact",
              *scroll(500, 400, -49.67, 2400), *scroll(1680, 717, 8.5, 2400),
              "ide: param set ide.panes interact yes"]
HERO = {"hero": [*HERO_LINES, "ide: focus"]}
# The hero's animation, docs/images/hero.avif, which the README shows over hero.png where
# a browser plays AVIF: the same scene with the cubes turning at the speed ray-cubes'
# manifest gives them, recorded a frame at a time for the loop and a seam after it. The
# seam crossfades into the loop's start, as the cubes' turns share no period to end it
# on. Its bytes differ from run to run, as the recording starts at a frame the lines'
# timing sets, and an AV1 encoder's differ by its version and the CPU. So no build makes
# it: a person runs --hero-avif when the hero's scene, or what it shows, changes.
HERO_LOOP = {"hero": [*HERO_LINES, "param set spin speed 1", "ide: focus"]}
LOOP_RATE = 60                # frames a second, as a project runs by default
LOOP_FRAMES = 6 * LOOP_RATE
SEAM_FRAMES = LOOP_RATE
AV1_CRF = 30                  # about 1.2 MB for the loop
AV1_PRESET = 6                # SVT-AV1's trade of time for size


# The terminal tile moves, the one of the three that does: from a cleared prompt, each line
# typed a stroke a picture and answered, the last answer held, and then the loop starts
# again at the cleared prompt, as control+l would clear it. The caret stays: it shows whole
# for 30 frames after a key reaches it (Caret.h), so these pictures are taken 12 frames
# after their last key, which runs in the picture's own frame, not the run's 300, which
# also keeps the release build's pictures step short. The cleared prompt's key is the
# chord's last let go: sent apart from its picture, it was 30 frames before it or not as
# the machine drew, and the caret showed there now and then. They are the last of their
# run, so no scene after them takes that wait.
TYPING_WAIT = 12
STROKE_MS = 120          # a key a picture, about as fast as a hand types
BEFORE_ENTER_MS = 600
ANSWERED_MS = 2000       # an answer read before the next line is typed
HELD_MS = 5000           # the last answer, before the loop clears it
CLEARED_MS = 1200


def typing(lines: list[str]) -> tuple[dict[str, list[str | tuple[str, ...]]],
                                      tuple[int, ...]]:
    """The terminal's pictures, each a stroke or an enter, and how long each shows."""
    scenes: dict[str, list[str | tuple[str, ...]]] = {
        "terminal-0": [*panels("maximize", "editor", desk=RAYS),
                       *panels("maximize", "terminal", desk=RAYS),
                       f"ide: focus {RAYS}.terminal.command-line",
                       f": param set cli.snapshot wait {TYPING_WAIT}", *park(0),
                       *CLEAR[:-1], (CLEAR[-1],)]}
    delays = [CLEARED_MS]
    for line in lines:
        for stroke in strokes(line):
            scenes[f"terminal-{len(scenes)}"] = [(f"input text {stroke}",)]
            delays.append(STROKE_MS)
        delays[-1] = BEFORE_ENTER_MS
        scenes[f"terminal-{len(scenes)}"] = ["input key down enter",
                                             ("input key up enter",)]
        delays.append(ANSWERED_MS)
    delays[-1] = HELD_MS
    return scenes, tuple(delays)


TERMINAL, TERMINAL_DELAYS = typing(["ls", "info rays"])
# Three squares side by side: the graph, a shader and the terminal, each given the window.
# The menubar hides first, as a drag on its divider does: at the zoom the squares' text
# reads at, it runs past their width, and the desk tabs at its end would cover its
# buttons. A switch of extras keeps every box where it shows, so arrange lays the
# bounce's own boxes out to fill the square.
TILES = {
    "tile-graph": ["ide: param set ide.menubar.bar size 0", *CLEAR, "view load ray-cubes",
                   *HELD, "cd bounce1",
                   *panels("maximize", "graph", desk=RAYS),
                   f"ide: param set {RAYS}.graph.graph extras no",
                   *arrange(f"{RAYS}.graph.graph"), *pause(5), *zoom_out(2),
                   *fit(600, 586, 3, 1200), "ide: zoom reset", *zoom(9), "ide: focus"],
    "tile-code": [*panels("maximize", "graph", desk=RAYS), "cd ..", "open Rays.comp",
                  *panels("maximize", "editor", desk=RAYS), "ide: focus"],
    **TERMINAL,
}
# The sections' pictures: the manifest beside its graph, the project in the whole window,
# the command line, the repository's top in the graph, and the ide inside its own graph.
# Ray-cubes is held from the perform picture on, as the hold's lines show in the manifest
# the editor holds. The manifest's graph shows no extras, in the rows MANIFEST_GRAPH places
# it in, from home, so it fills its square; the repository's top, in the same graph, shows
# none either, so no file or folder named from a dot. The ide's is too wide for its area, so
# home fits it, and its picture has the text three steps smaller, for its bars.
# A hide lets the terminal's nodes go, so the command line's picture shows it again first.
# The manifest's nodes past its opening comments and its first connections: the
# editor's wheel moves 3 rows a step, so these steps bring row 134, sky's, to the top.
MANIFEST_ROWS = -44.34
# Ray-cubes' graph in three rows, so it fills the square beside the manifest: what feeds
# the bounces, the bounces, then what draws their light; at zoom 1, on the ground's lines.
MANIFEST_GRAPH = """\
place camera = 24 72
place lamp = 24 192
place grid = 24 288
place floor = 24 384
place /view.vlp = 24 480
place spin = 192 72
place rays = 192 168
place join = 384 72
place place = 552 72
place bounce1 = 24 600
place bounce2 = 336 600
place bounce3 = 648 600
place sky = 24 960
place smooth = 216 960
place meter = 216 1056
place tone = 408 960
place screen = 624 960
"""
DETAILS = {
    "manifest": [*CLEAR, "view load ray-cubes", "open",
                 *panels("hide", "output", "terminal", "tree", desk=RAYS),
                 f"ide: param set {RAYS}.graph.graph extras no", *home(RAYS), *zoom(3),
                 *scroll(480, 540, MANIFEST_ROWS, 1920), "ide: focus"],
    "perform": [*HELD, "ide: mode perform"],
    "cli": ["ide: mode edit", "ide: zoom reset", *zoom(5),
            *panels("show", "terminal", desk=RAYS),
            *panels("maximize", "terminal", desk=RAYS),
            f"ide: focus {RAYS}.terminal.command-line", *CLEAR, *typed("help"),
            *typed("ls"), *typed("info rays"), "ide: focus"],
    "graph-repository": [*panels("maximize", "terminal", "graph", desk=RAYS), *zoom_out(7),
                         f"ide: param set {RAYS}.graph.graph extras no",
                         *graph("../../"), *pause(60), *fit(960, 560, 1, 1920),
                         "ide: zoom reset", *zoom(5), "ide: focus"],
    "graph-ide": [*zoom_out(3), *INSIDE_IDE, *pause(5), "ide: focus"],
}
# The ide at work, a run of its own: the graph wide over the rest, the tree thin beside it,
# two boxes showing previews the terminal asked for; under them the terminal, a panel of
# conversations and the project. The plus of the terminal's panel starts a conversation,
# whose tab then splits off into a panel of its own; a tab split off shows no welcome, so
# that panel's plus starts a second, which does. The editor stays hidden, for the room.
IDE_AT_WORK = {
    "ide": [*CLEAR, *typed("view load ray-cubes"), *HELD,
            *panels("hide", "editor", desk=RAYS),
            f"ide: panel move {RAYS}.output-panel {RAYS}.terminal-panel right 0.34",
            f"ide: focus {RAYS}.terminal.command-line", *CLEAR, *typed("info rays"),
            *typed("graph preview tone.picture"),
            *typed("graph preview rays/Rays.comp 1-8"),
            f"ide: panel move {RAYS}.terminal-panel {RAYS}.terminal-panel middle", *pause(3),
            f"ide: panel move {RAYS}.terminal-panel {RAYS}.terminal-panel right 0.5",
            f"ide: panel move {RAYS}.terminal2-panel {RAYS}.terminal2-panel middle",
            *pause(3), *ratio("top", 0.14, RAYS), *ratio("dock", 0.45, RAYS), *zoom(2),
            "ide: focus"],
}


def level(folder: str, steps: int) -> list[str]:
    """A level of the dive, shown with the text at its height, where each fits. The wheel
    waits for the relations part, which adds columns as it reads the level's files. Then
    the text grows four steps, so the bars read in the README's column. A level that fits
    at that zoom keeps its home."""
    return [*graph(folder), *pause(60), *(fit(1200, 441, steps, 2400) if steps else []),
            *zoom(4)]


# A dive through the repository in the graph, a level a frame, down to the part that draws
# the graph, and the ide inside its own graph. Each level starts with the text at its
# height again.
DIVE = {
    "level-0": [*panels("maximize", "graph"), *level("./", 4)],
    "level-1": ["ide: zoom reset", *level("src/", 0)],
    "level-2": ["ide: zoom reset", *level("src/runtime/", 2)],
    "level-3": ["ide: zoom reset", *level("src/runtime/recipes/vulpen/", 0)],
    "level-4": ["ide: zoom reset", *level("src/runtime/recipes/vulpen/library/", 0)],
    "level-5": ["ide: zoom reset", *level("src/runtime/recipes/vulpen/library/parts/", 4)],
    "level-6": ["ide: zoom reset", *level("src/runtime/recipes/vulpen/library/parts/graph/", 1)],
    "level-7": [*INSIDE_IDE, *pause(5), "ide: focus"],
}
# The strips between the README's sections, each as wide as the hero, so a page shows them
# at its scale. Each ends with the pointer at rest where no tooltip shows: the menubar's
# empty middle.
REST = ["input pointer 1200 2"]


def beside(moved: str, target: str, side: str, share: float) -> str:
    """A ray-cubes panel moved beside another, taking that share of its room."""
    return f"ide: panel move {RAYS}.{moved}-panel {RAYS}.{target}-panel {side} {share}"


# What ray-cubes costs, drawn with no GPU, taken by hand on lavapipe (--by-hand): its
# graph twice, one box filled by what it costs the GPU a frame, the other by the CPU,
# under them the terminal answering probe stats, beside ray-cubes as it draws there. The
# tree and the editor go from the desk, and the output panel hides, so the graph over the
# terminal alone span the window, as a move's share is of the target's place once every
# panel shows; then the output panel moves right of the terminal, and the graph onto
# itself, which splits it into a copy. A move's share still counts the room of panels
# closed, so the top's split, where the tree and the editor were, goes to its least first,
# and the graph's place starts at the window's left. The wheel over the output panel zooms
# the render until it covers the pane, with interact off a few frames first, so the wheel
# reaches the picture. What each costs is measured, so the picture differs from run to
# run, and no build takes it.
HEAT = {"heat": [
    *CLEAR, "view load ray-cubes", *HELD, *zoom(3),
    *panels("close", "tree", "editor", desk=RAYS), *panels("hide", "output", desk=RAYS),
    beside("output", "terminal", "right", 0.5), *ratio("top", 0.001, RAYS),
    beside("graph", "graph", "right", 0.5), f"ide: param set {RAYS}.graph.graph heat gpu",
    f"ide: param set {RAYS}.graph.graph extras no", *arrange(f"{RAYS}.graph.graph"),
    f"ide: param set {RAYS}.graph2.graph heat cpu",
    f"ide: param set {RAYS}.graph2.graph extras no", *arrange(f"{RAYS}.graph2.graph"),
    f"ide: focus {RAYS}.terminal.command-line", *CLEAR, *typed("probe stats"),
    "ide: param unset ide.panes interact", *pause(5), *scroll(1440, 900, 6, 1920),
    "ide: param set ide.panes interact yes", *pause(55),
    *REST, "ide: focus"]}
# The triangles' graphs, in the order the README's table gives them, each at home in a
# window a seventh of the strip, its view closed before the next loads, so the menubar
# names only the cli and the one shown. The row cuts the menubar above the graph's tab
# and the graph's bar below it, which crowd a window this narrow.
TRIANGLES = ("triangle-shaders", "triangle-wire", "triangle-compute", "triangle",
             "triangle-points", "triangle-files", "triangle-twin")
GRAPHS = {f"triangles-{name}": [*(["view close"] if at else []), f"view load {name}",
                                *panels("maximize", "graph", desk=f"ide.desks.{name}"),
                                *pause(3), *REST, "ide: focus"]
          for at, name in enumerate(TRIANGLES)}
# The closing band: life as it starts, in perform mode, held after a set count of
# generations, the upper half of its window, so the sphere rises from the band's foot.
# Its eye nearer than life's 3, so the sphere's top half nearly fills the band's height.
CLOSING = {"closing": ["view load life", "param set engine generations 20",
                       "param set camera eye 0,0,-2.3", "ide: mode perform",
                       "ide: focus"]}
CLOSING_SIZE = (2400, 864)  # the most the snapshot reads at this width
README = Pictures(IMAGES, (Run(HERO, size=WIDE), Run(TILES, size="1200x1200"),
                           Run(DETAILS,
                               files={"projects/ray-cubes/.vulpen/graph.ini": MANIFEST_GRAPH}),
                           Run(IDE_AT_WORK), Run(DIVE, size=WIDE),
                           Run(GRAPHS, size="340x300"),
                           Run(CLOSING, size="{}x{}".format(*CLOSING_SIZE))),
                  {"tile-terminal": Animation(tuple(TERMINAL), TERMINAL_DELAYS),
                   "dive": Animation(tuple(DIVE), 2200)},
                  {"strip-triangles": Row(tuple(GRAPHS), top=32, bottom=28),
                   "strip-closing": Row(("closing",), bottom=CLOSING_SIZE[1] // 2)})
# Taken by hand only, as their bytes differ from run to run.
BY_HAND = Pictures(IMAGES, (Run(HEAT),))


def copy_tree(into: Path) -> None:
    """The files git lists, as fetch-statistics.py counts them, and an empty .git, where
    the graph finds the repository's top."""
    listed = subprocess.run(["git", "ls-files", "-z", "--cached", "--others",
                             "--exclude-standard"], cwd=ROOT, check=True,
                            capture_output=True).stdout.decode().split("\0")
    for path in filter(None, listed):
        if (ROOT / path).is_file():
            (into / path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ROOT / path, into / path)
    (into / ".git").mkdir()


def recorded(picture: Path, frames: int) -> str:
    """The files the snapshot part records a picture into, as a printf pattern: its name,
    then each frame's number from 1, as wide as the count."""
    return str(picture.with_name(f"{picture.stem}-%0{len(str(frames))}d{picture.suffix}"))


# The copy is the run's working folder, and what the run writes for this script stays in
# the folder holding it, out of the graph of the repository. With frames above 1, each
# scene is recorded: that many frames in a row, into the files recorded() names.
def take(binary: Path, run: Run, into: Path, frames: int = 1) -> dict[str, Path]:
    tree = into / NAME
    copy_tree(tree)
    if run.theme:
        shutil.copyfile(ROOT / run.theme, tree / THEME)
    for path, text in run.files.items():
        (tree / path).parent.mkdir(parents=True, exist_ok=True)
        (tree / path).write_text(text, encoding="utf-8")
    (into / "setup.txt").write_text(SETUP, encoding="utf-8")
    said = into / "said.txt"
    # No display, so a scene that would open a window fails loud instead of covering the
    # person's screen. No Claude Code either, as the tests set it: the ai part fetches the
    # plan's use for a terminal shown, which would put the person's in a picture, and when
    # it comes depends on the clock.
    env = {key: value for key, value in os.environ.items()
           if key not in ("DISPLAY", "WAYLAND_DISPLAY")} | {"VULPEN_CLAUDE": ""}
    files = (into / f"{count}" for count in itertools.count())
    with said.open("w") as out:
        vulpen = subprocess.Popen([binary, "src/runtime/recipes/vulpen/cli/view.vlp", "--size",
                                   run.size, "--fps", "0", "--source", into / "setup.txt"],
                                  cwd=tree, env=env, text=True, stdin=subprocess.PIPE,
                                  stdout=out, stderr=subprocess.STDOUT)

        def wait_for(file: Path, after: str) -> None:
            deadline = time.monotonic() + TIMEOUT_S
            while not file.exists():
                if vulpen.poll() is not None or time.monotonic() > deadline:
                    vulpen.kill()
                    sys.exit(f"vulpen saved no {file.name} after {after}:\n"
                             f"{said.read_text(errors='replace')}")
                time.sleep(POLL_S)

        # Each line saving a file is written once the one before saved its own, so it runs
        # a frame later at least, and the next line of the scene once what this one set off
        # has passed from node to node, as a person types.
        def send(line: str) -> None:
            vulpen.stdin.write(f"{line}\n")
            for _ in range(FRAMES_A_LINE):
                file = next(files)
                vulpen.stdin.write(f"log save {file}\n")
                vulpen.stdin.flush()
                wait_for(file, line)

        # The desks part adds the ide's desk in the first frame, built for the next: a log
        # saved first, so a scene's first line, which may name the desk, runs after it.
        settled = next(files)
        vulpen.stdin.write(f"log save {settled}\n")
        vulpen.stdin.flush()
        wait_for(settled, "the start")
        pictures = {}
        if frames > 1:
            send(f": param set cli.snapshot frames {frames}")
        for name, lines in run.scenes.items():
            together = lines[-1] if lines and isinstance(lines[-1], tuple) else ()
            for line in lines[:len(lines) - bool(together)]:
                send(line)
            pictures[name] = into / f"{name}.png"
            # In one write, so they reach vulpen for one frame.
            vulpen.stdin.write("".join(f"{line}\n" for line in together)
                               + f": param set cli.snapshot file {pictures[name]}\n")
            vulpen.stdin.flush()
            # A frame at a time, so each waits TIMEOUT_S at most, however long it records.
            for file in ([pictures[name]] if frames == 1 else
                         [Path(recorded(pictures[name], frames) % count)
                          for count in range(1, frames + 1)]):
                wait_for(file, name)
        # The scenes hold ray-cubes still by params no view save keeps, which plain quit
        # refuses to lose; the copy goes once the run ends, so nothing is lost.
        vulpen.stdin.write("quit force\n")
        vulpen.stdin.close()
        try:
            code = vulpen.wait(TIMEOUT_S)
        except subprocess.TimeoutExpired:  # not left running on the copy and the GPU
            vulpen.kill()
            sys.exit(f"vulpen did not end after quit force:\n"
                     f"{said.read_text(errors='replace')}")
    errors = [line for line in said.read_text(errors="replace").splitlines() if ERROR in line]
    if code != 0 or errors:
        sys.exit(f"vulpen exited {code}:\n" + "\n".join(errors))
    return pictures


def chunks(png: bytes) -> list[tuple[bytes, bytes]]:
    """A PNG's chunks, each its type and its data."""
    found, at = [], len(PNG)
    while at < len(png):
        (length,) = struct.unpack(">I", png[at:at + 4])
        found.append((png[at + 4:at + 8], png[at + 8:at + 8 + length]))
        at += 12 + length
    return found


def chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def unfiltered(found: list[tuple[bytes, bytes]], width: int, size: int) -> list[bytes]:
    """A picture's rows of pixels, its image data inflated and each row's filter undone,
    as the PNG format defines its five, for size bytes a pixel."""
    data = zlib.decompress(b"".join(data for kind, data in found if kind == b"IDAT"))
    stride = width * size
    rows: list[bytes] = []
    above = bytearray(stride)
    for at in range(0, len(data), stride + 1):
        how, line = data[at], bytearray(data[at + 1:at + 1 + stride])
        if how == 2:  # up, the most common, at C speed
            line = bytearray(map(lambda this, over: (this + over) & 255, line, above))
        elif how in (1, 3, 4):  # sub, average, Paeth
            for i in range(stride):
                left = line[i - size] if i >= size else 0
                corner = above[i - size] if i >= size else 0
                if how == 1:
                    guess = left
                elif how == 3:
                    guess = (left + above[i]) // 2
                else:  # whichever of the three is nearest left + above - corner
                    to_left, to_above = abs(above[i] - corner), abs(left - corner)
                    to_corner = abs(left + above[i] - 2 * corner)
                    if to_left <= to_above and to_left <= to_corner:
                        guess = left
                    elif to_above <= to_corner:
                        guess = above[i]
                    else:
                        guess = corner
                line[i] = (line[i] + guess) & 255
        rows.append(bytes(line))
        above = line
    return rows


def changed(before: list[bytes], after: list[bytes], size: int) -> tuple[int, int, int, int]:
    """The smallest box holding every pixel that differs, as x, y, width and height; a
    pixel's box where none does, as a frame is never empty."""
    rows = [y for y, (old, new) in enumerate(zip(before, after)) if old != new]
    if not rows:
        return 0, 0, 1, 1
    first, last = len(after[0]), 0
    for y in rows:
        old, new = before[y], after[y]
        first = min(first, next(i for i in range(len(new)) if old[i] != new[i]))
        last = max(last, next(i for i in reversed(range(len(new))) if old[i] != new[i]))
    x = first // size
    return x, rows[0], last // size + 1 - x, rows[-1] + 1 - rows[0]


def stored(data: bytes) -> bytes:
    """Data as a zlib stream that compresses nothing, its blocks stored as they are."""
    blocks = [data[at:at + 0xFFFF] for at in range(0, len(data), 0xFFFF)] or [b""]
    out = [b"\x78\x01"]
    for index, block in enumerate(blocks):
        final = 1 if index == len(blocks) - 1 else 0
        out.append(struct.pack("<BHH", final, len(block), len(block) ^ 0xFFFF) + block)
    return b"".join(out) + struct.pack(">I", zlib.adler32(data))


# A frame of an animation that differs from the one before in a box of at most this many
# bytes of pixels is that box alone, stored uncompressed, so a frame where a key was typed
# costs a few kilobytes, not its picture's hundred. Any other frame is its picture's own
# image data, copied.
BOX_BYTES = 64 * 1024


def animated(pictures: list[bytes], delay_ms: int | tuple[int, ...]) -> bytes:
    """The pictures as the frames of an animated PNG that loops. A frame's image data is its
    picture's own or the box of it that changed, stored, so no compressor's choices enter
    and the bytes follow from the pictures' alone (C01). One run takes them, so they share
    a size and a format."""
    delays = (delay_ms,) * len(pictures) if isinstance(delay_ms, int) else delay_ms
    if len(delays) != len(pictures):
        sys.exit("an animation names a delay for each of its pictures, or one for all")
    read = [chunks(picture) for picture in pictures]
    header = read[0][0][1]  # IHDR, which a PNG holds first
    if any(found[0][1] != header for found in read):
        sys.exit("an animation's pictures differ in size or format")
    width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", header)
    if depth != 8 or color not in (2, 6) or interlace:
        sys.exit("an animation's pictures are RGB or RGBA, 8 bits a channel, not interlaced")
    size = 3 if color == 2 else 4
    rows = [unfiltered(found, width, size) for found in read]
    out = [PNG, chunk(b"IHDR", header), chunk(b"acTL", struct.pack(">II", len(read), 0))]
    sequence = itertools.count()  # fcTL and fdAT count in one sequence
    for index, (found, delay) in enumerate(zip(read, delays)):
        x, y, across, down = (changed(rows[index - 1], rows[index], size) if index else
                              (0, 0, width, height))
        if index and across * down * size <= BOX_BYTES:
            data = [stored(b"".join(b"\0" + row[x * size:(x + across) * size]
                                    for row in rows[index][y:y + down]))]
        else:
            x, y, across, down = 0, 0, width, height
            data = [data for kind, data in found if kind == b"IDAT"]
        out.append(chunk(b"fcTL", struct.pack(">IIIIIHHBB", next(sequence), across, down,
                                              x, y, delay, 1000, 0, 0)))
        out += [chunk(b"IDAT", part) if index == 0 else
                chunk(b"fdAT", struct.pack(">I", next(sequence)) + part) for part in data]
    out.append(chunk(b"IEND", b""))
    return b"".join(out)


# A row is compressed, as a strip stored whole would weigh megabytes, at a level fixed
# here, so its bytes follow from the pictures and zlib alone.
ROW_LEVEL = 9


def joined(pictures: list[bytes], top: int = 0, bottom: int = 0) -> bytes:
    """The pictures side by side as one PNG, each row of pixels theirs end to end, but the
    top and bottom rows cut, unfiltered and compressed at ROW_LEVEL."""
    read = [chunks(picture) for picture in pictures]
    heads = [struct.unpack(">IIBBBBB", found[0][1]) for found in read]
    if len({head[1:] for head in heads}) != 1:
        sys.exit("a row's pictures differ in height or format")
    _, height, depth, color, _, _, interlace = heads[0]
    if depth != 8 or color not in (2, 6) or interlace:
        sys.exit("a row's pictures are RGB or RGBA, 8 bits a channel, not interlaced")
    size = 3 if color == 2 else 4
    rows = [unfiltered(found, head[0], size)[top:height - bottom]
            for found, head in zip(read, heads)]
    data = b"".join(b"\0" + b"".join(parts) for parts in zip(*rows))
    header = struct.pack(">IIBBBBB", sum(head[0] for head in heads), height - top - bottom,
                         depth, color, 0, 0, 0)
    return b"".join([PNG, chunk(b"IHDR", header),
                     chunk(b"IDAT", zlib.compress(data, ROW_LEVEL)), chunk(b"IEND", b"")])


def write(binary: Path, pictures: Pictures) -> None:
    taken: dict[str, bytes] = {}
    with tempfile.TemporaryDirectory(prefix="vulpen-images-") as folder:
        for count, run in enumerate(pictures.runs):
            into = Path(folder) / f"{count}"
            into.mkdir()
            for name, picture in take(binary, run, into).items():
                taken[name] = picture.read_bytes()
    for name, animation in pictures.animations.items():
        taken[name] = animated([taken[frame] for frame in animation.frames],
                               animation.delay_ms)
    for name, row in pictures.rows.items():
        taken[name] = joined([taken[frame] for frame in row.frames], row.top, row.bottom)
    frames = {frame for joint in (*pictures.animations.values(), *pictures.rows.values())
              for frame in joint.frames}
    pictures.folder.mkdir(parents=True, exist_ok=True)
    for name, data in taken.items():
        if name not in frames:  # a frame shows in its animation alone
            save(pictures.folder / f"{name}.png", data)


def save(image: Path, data: bytes) -> None:
    """The file written only when its bytes changed, through a temp file renamed over it,
    so a killed run never leaves half a file (RA04)."""
    if image.exists() and image.read_bytes() == data:
        return
    temporary = image.with_name(f"{image.name}.tmp")
    temporary.write_bytes(data)
    temporary.replace(image)
    print(f"wrote {image.relative_to(ROOT).as_posix()}")


def avif(picture: Path, into: Path) -> bytes:
    """The recorded frames as an animated AVIF that loops. It starts a seam's length in,
    and over its last seam the frames recorded past the loop crossfade into the first
    ones, after which it starts again, so its end meets its start."""
    if shutil.which("ffmpeg") is None:
        sys.exit("--hero-avif needs ffmpeg, built with SVT-AV1 (libsvtav1), on the PATH")
    pattern, seam_s = recorded(picture, LOOP_FRAMES + SEAM_FRAMES), SEAM_FRAMES / LOOP_RATE
    out = into / "hero.avif"
    encoded = subprocess.run(
        ["ffmpeg", "-loglevel", "error", "-y",
         "-framerate", f"{LOOP_RATE}", "-start_number", f"{SEAM_FRAMES + 1}", "-i", pattern,
         "-framerate", f"{LOOP_RATE}", "-start_number", "1", "-t", f"{seam_s}", "-i", pattern,
         "-filter_complex", f"xfade=transition=fade:duration={seam_s}:"
         f"offset={(LOOP_FRAMES - SEAM_FRAMES) / LOOP_RATE},format=yuv420p",
         "-c:v", "libsvtav1", "-preset", f"{AV1_PRESET}", "-crf", f"{AV1_CRF}",
         "-loop", "0", out], capture_output=True, text=True)
    if encoded.returncode != 0:
        sys.exit(f"ffmpeg could not encode the hero's loop:\n{encoded.stderr}")
    return out.read_bytes()


def write_hero_avif(binary: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="vulpen-images-") as folder:
        picture = take(binary, Run(HERO_LOOP, size=WIDE), Path(folder),
                       LOOP_FRAMES + SEAM_FRAMES)["hero"]
        save(IMAGES / "hero.avif", avif(picture, Path(folder)))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--binary", type=Path, help="the release build's vulpen, to run")
    parser.add_argument("--hero-avif", action="store_true",
                        help="record the hero's animation into docs/images/hero.avif, by "
                             "hand, in place of the pictures: needs ffmpeg with SVT-AV1")
    parser.add_argument("--by-hand", action="store_true",
                        help="take the pictures whose bytes differ from run to run, by "
                             "hand, in place of the others")
    arguments = parser.parse_args()
    if (arguments.hero_avif or arguments.by_hand) and not arguments.binary:
        parser.error("--hero-avif and --by-hand take with the vulpen --binary names")
    if arguments.hero_avif:
        write_hero_avif(arguments.binary.resolve())
    elif arguments.by_hand:
        write(arguments.binary.resolve(), BY_HAND)
    elif arguments.binary:
        write(arguments.binary.resolve(), README)


if __name__ == "__main__":
    main()
