"""What the test scripts and tools share: running vulpen as a user would, whole (run) or
kept running and driven by lines (Live), and reading what it said.

A run ends in a problem when anything prints a Vulkan validation message or a sanitizer
report (RVK00, A03), whatever else it checks.
"""
import os
import re
import shutil
import subprocess
import tempfile
import threading
import time
from collections import deque
from collections.abc import Callable
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
EXAMPLES = ROOT / "projects"  # the example projects, wave and triangle
PROBLEM = re.compile(r"Validation (?:Error|Warning|Performance Warning):|runtime error:"
                     r"|ERROR: \w+Sanitizer|WARNING: ThreadSanitizer")
OUT = re.compile(r"\{out\} (.*)$")
DEVICE = re.compile(r"\{gpu\} runs on (.*)$")
# The start view and the ide's, from a tree's top.
CLI = Path("src/runtime/recipes/vulpen/cli/view.vlp")
IDE = Path("src/runtime/recipes/vulpen/ide/view.vlp")
# The ide's window taken as an image, so it draws with no display to open it on.
SNAPSHOT = "connect snapshot ide: cli.snapshot.picture"
ERROR = "{!!!}"
WARNING = "{ ! }"
# A line of the log, by its tag, after the time or the blanks in its place; anything else
# is a command's answer.
LOGGED = re.compile(r"^(?: \d{4}-\d\d-\d\d \d\d:\d\d:\d\d | {21})\{([^}]*)\} ?(.*)$")
# A node's warning as it binds, as a Texture nothing fills yet: what the lines so far made
# of the node, as its errors are.
BOUND_WARNING = re.compile(r"\{ ! \} \S+ node \S+: ")
# A frame's mark: the session saved to a file of this name and the mark's number, which
# changes no view and is no step to undo, refuses nothing and shows in no terminal, and
# whose answer names the file.
MARK = "live-mark-"
# What quit force says of the work it set aside before it put the projects back: the file
# of its lines, beside a folder of that name without the ending, which holds the copies.
DROPPED = re.compile(r"quit force set aside what no view save kept: --source (.+?) replays it")
MARKED = re.compile(rf"^saved the session to .*{MARK}(\d+)\.log$")
STARTED = "a file changed; building"
FAILED = re.compile(r"live: the build of .+ failed")
BUILT = re.compile(rf"built in [\d.]+ s and swapped|{FAILED.pattern}")
# What a compiler, make or cmake says of a file a line removed or renamed while the build
# read it: the build failed on the line, not on the code.
VANISHED = re.compile(r"No such file|unable to open input file|No rule to make target"
                      r"|Cannot find source file")
# The head of an error cmake names over the lines under it, which hold its words.
CMAKE_HEAD = re.compile(r"^CMake Error at .*:$")
# What a run says as it ends while a build of its runs, the live build's or quit
# restart's: it ends once the build does. Stopped from outside before that, it leaves the
# build running alone with its log held. On Windows the next run's build then fails on
# that file in use, and on any system the two build side by side. Visual Studio's build
# takes minutes once cmake wrote its projects anew.
BUILDS_ON = "a build runs: "
BUILD_S = 600        # for that build
ANSWER_S = 60        # for a frame to pass, unless a run says otherwise
QUIT_S = 10          # for quit to end the run, before quit force or a stop from outside
# For quit force, which first sets aside the lines that make the ide's view as it is, and
# unfolds the view after each: 31 seconds for the 609 lines of three desks, in a debug
# build of Visual Studio's on a laptop.
FORCE_S = 180
LEFT_S = 5           # for the last of what a run said, once it ended
POLL_S = 0.01        # between looks at what no line of the run tells
SETTLE_S = 0.4       # between looks at whether the live build is idle
SETTLE_ROUNDS = 240  # at most, before the build counts as never idle
TAIL_LINES = 20      # of what vulpen said last, when it ends or hangs
# What those leave out: what nodes, the GPU and its memory say as a run goes.
QUIET = ("{mem}", "{nod}", "{gpu}", "{dbg}")


def unmark(view: Path, process: int) -> None:
    """Takes away the mark a run ended by the test's own signal left in its start
    view's .vulpen folder, while it still names that run's process, so the next run
    there, a person's own after the tests, is not taken for one after a crash."""
    mark = view.parent / ".vulpen" / "running.ini"
    try:
        if f"process = {process}" in mark.read_text(encoding="utf-8").splitlines():
            mark.unlink()
    except OSError:
        pass


def undrop(said: str) -> None:
    """Takes away what a test's own quit force set aside in its start view's .vulpen
    folder, by what the run said: the test dropped that work by its line, and each run
    would leave a set more there, beside those a person's own endings left."""
    for found in DROPPED.finditer(said):
        lines = Path(found.group(1))
        lines.unlink(missing_ok=True)
        shutil.rmtree(lines.with_suffix(""), ignore_errors=True)  # the files' copies


def environment(headless: bool = True) -> dict[str, str]:
    """A headless run takes the driver the build chose for tests (lavapipe), when it
    found one; a window takes the machine's own GPU, and so does every run when
    VULPEN_OWN_GPU is set, even one whose caller named a driver, as a nightly that keeps
    the rest on lavapipe does: the preset that sets it is there to test the GPU. No run
    asks the person's Claude Code, as one in a window fetches the plan's use."""
    env = dict(os.environ)
    env["VULPEN_CLAUDE"] = ""  # no run asks the person's Claude Code, as agent.py reads
    driver = env.get("VULPEN_TEST_DRIVER")
    if env.get("VULPEN_OWN_GPU"):
        for named in ("VK_DRIVER_FILES", "VK_ICD_FILENAMES"):
            env.pop(named, None)
    elif headless and driver:
        env["VK_DRIVER_FILES"] = driver
    return env


def windowless() -> dict[str, str]:
    """environment()'s for a headless run whose lines may ask for a window, as a scene's or
    a mutation's: with no display it fails loud instead of opening one on the person's
    screen."""
    return {key: value for key, value in environment().items()
            if key not in ("DISPLAY", "WAYLAND_DISPLAY")}


def run(vulpen: str, arguments: list, headless: bool = True,
        timeout: float = 600, env: dict[str, str] | None = None,
        typed: str = "") -> tuple[int, str]:
    """The exit code and everything the run printed; typed is its standard input. The
    timeout is for a run that never ends. One in a live build ends once its build does:
    ten seconds of Visual Studio's with nothing to build, and over two minutes beside
    check.py full's sweep."""
    done = subprocess.run([vulpen, *map(str, arguments)], capture_output=True, text=True,
                          errors="replace", timeout=timeout, input=typed,
                          env=env if env is not None else environment(headless))
    return done.returncode, done.stdout + done.stderr


def cli(script: Path, setup: list[str], size: str, *more: str) -> list:
    """The arguments of a run of the cli from a tree's top, with no pause between frames,
    drawing into an image of a size, and more: it runs the setup's lines first, from the
    script they are written to."""
    script.write_text("".join(f"{line}\n" for line in setup), encoding="utf-8",
                      newline="\n")
    return [CLI, "--fps", "0", "--size", size, "--source", script, *more]


def hosting_ide(ide: Path | str, *words: str) -> list[str]:
    """The setup of a run of the cli that hosts the ide's view with no window: the
    snapshot part takes its picture from the first frame, with these words of its node."""
    return [f"view add ide {ide}", " ".join(["node add cli.snapshot recipe=snapshot", *words]),
            SNAPSHOT]


class Ended(Exception):
    """vulpen ended, or stopped answering, while more was to come."""


class Live:
    """A vulpen kept running and driven by lines, as a person types them at its terminal.
    What it says is read as it goes, so its pipe never fills, and added to a file too
    where one is named. A frame has passed once a mark sent comes back, as each frame runs
    the lines that came since the one before. What no line asked for, a warning, a live
    build failing on code, a validation message or a sanitizer report, gathers in problems
    as the lines are taken; every error, those too that a line was sent for, in wrong."""

    def __init__(self, vulpen: Path | str, arguments: list, said: Path | None = None,
                 cwd: Path | None = None, env: dict[str, str] | None = None,
                 typed: bool = True, listen: bool = True, timeout: float = ANSWER_S):
        """typed, whether it takes lines; listen, whether what it says is kept for new()
        and wait_for(), as a run of hours nobody reads would only fill memory; timeout,
        the seconds a frame may take."""
        self.listen, self.timeout = listen, timeout
        self.lines: deque[str] = deque()  # said, and not taken yet
        self.latest: deque[str] = deque(maxlen=TAIL_LINES)
        self.wrong: list[str] = []
        self.problems: list[tuple[str, list[str]]] = []
        self.building = False   # whether the live build runs, by what it said
        self.builds_on = False  # whether it said its end waits for a build
        self.dropped: list[str] = []  # what its quit force said it set aside
        self.marked = tempfile.TemporaryDirectory(prefix="vulpen-live-")
        self.marks = self.passed = 0
        self.last = "the start"  # the line sent last, which a run that ends names
        self.killed = ""         # why it was ended from here
        self.file = said.open("a", buffering=1, encoding="utf-8") if said else None
        self.process = subprocess.Popen(
            [vulpen, *map(str, arguments)], cwd=cwd, env=env or windowless(), text=True,
            encoding="utf-8", errors="replace", stdin=subprocess.PIPE if typed else None,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.came = threading.Condition()  # held for what the reader writes
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self) -> None:
        for line in self.process.stdout:
            line = line.rstrip("\n")
            if self.file:
                self.file.write(f"{line}\n")
            with self.came:
                if marked := MARKED.search(line):
                    self.passed = int(marked.group(1))
                elif MARK not in line:  # its line, said at the debug level
                    self.heard(line)
                self.came.notify_all()

    def heard(self, line: str) -> None:
        if self.listen:
            self.lines.append(line)
        if BUILDS_ON in line:
            self.builds_on = True
        if DROPPED.search(line):
            self.dropped.append(line)
        if ERROR in line or PROBLEM.search(line):
            self.wrong.append(line)
        if not any(noise in line for noise in QUIET):
            self.latest.append(line)

    def alive(self) -> bool:
        return self.process.poll() is None

    def why_ended(self) -> str:
        code = self.process.poll()
        why = self.killed or ("vulpen stopped answering" if code is None
                              else f"vulpen ended, exit {code}")
        return f"{why}, after {self.last!r}"

    def tail(self) -> list[str]:
        """What it said last, but the marks and what nodes and the GPU say, as a run that
        ends or hangs says why there."""
        with self.came:
            return list(self.latest)

    def write(self, text: str, flush: bool = True) -> None:
        try:
            self.process.stdin.write(text)
            if flush:
                self.process.stdin.flush()
        except (OSError, ValueError):  # it ended, and closed its end
            try:
                self.process.wait(LEFT_S)
            except subprocess.TimeoutExpired:
                pass
            raise Ended(self.why_ended()) from None

    def type(self, *lines: str) -> None:
        """The lines, for one frame, and no wait for it."""
        self.last = lines[-1]
        self.write("".join(f"{line}\n" for line in lines))

    def wait(self, done: Callable[[], bool], timeout: float | None = None) -> None:
        """Until done says so, asked as each line comes and every POLL_S; where the run
        ends first, or the time does, which ends it, Ended says after which line."""
        timeout = self.timeout if timeout is None else timeout
        deadline = time.monotonic() + timeout
        with self.came:
            while not done():
                if not self.alive():
                    # Its last lines may still be on their way, but not for long: a build
                    # it left running may hold the pipe open.
                    until = time.monotonic() + LEFT_S
                    while not done():
                        if not self.reader.is_alive() or time.monotonic() > until:
                            raise Ended(self.why_ended())
                        self.came.wait(POLL_S)
                    return
                if time.monotonic() > deadline:
                    # Said here, as Windows gives a killed run exit 1, as a failed one's.
                    self.killed = f"vulpen did not answer within {timeout:.0f} s"
                    self.process.kill()
                    self.process.wait()
                    raise Ended(self.why_ended())
                self.came.wait(POLL_S)

    def wait_for(self, words: str, timeout: float | None = None) -> str:
        """The first line to come that holds the words or an error, taking those before."""
        found: list[str] = []

        def came() -> bool:
            while self.lines and not found:
                line = self.lines.popleft()
                if words in line or ERROR in line:
                    found.append(line)
            return bool(found)

        self.wait(came, timeout)
        return found[0]

    def new(self) -> list[str]:
        """What it said since this was last asked, but the marks."""
        with self.came:
            said = list(self.lines)
            self.lines.clear()
        self.follow(said)
        return said

    def frames(self, count: int = 1, timeout: float | None = None) -> list[str]:
        """What it said until count frames had passed."""
        for _ in range(count):
            self.marks += 1
            mark = Path(self.marked.name, f"{MARK}{self.marks}.log")
            self.write(f'log save "{mark.as_posix()}"\n')
            try:
                self.wait(lambda: self.passed == self.marks, timeout)
            except Ended:
                self.new()  # for the problems in it
                raise
            mark.unlink()
        return self.new()

    def send(self, *lines: str, frames: int = 1) -> list[str]:
        """The lines, in one frame, and what was said until frames had passed."""
        if lines:
            self.last = lines[-1]
            self.write("".join(f"{line}\n" for line in lines), flush=False)
        return self.frames(frames)

    def expected(self, line: str) -> bool:
        """Whether a line sent asked for this warning, as a tool that sends such says."""
        return False

    def follow(self, said: list[str]) -> None:
        """Follows the live build, and gathers what no line asked for."""
        for at, line in enumerate(said):
            if STARTED in line:
                self.building = True
            elif BUILT.search(line):
                self.building = False
            if FAILED.search(line):
                self.failed(said[at + 1:])
            elif warned(line) and not BOUND_WARNING.search(line) and not self.expected(line):
                self.problems.append(("a warning", [line.strip()]))
            elif PROBLEM.search(line):
                self.problems.append(("a validation message or sanitizer report",
                                      [line.strip()]))

    def failed(self, after: list[str]) -> None:
        """A live build that failed, by what the compilers said, which follows untagged.
        One that says a file is gone, and names no error beside that, failed on the lines
        that moved the file: a compiler says it in an error of its own, make in a line
        that is none, and cmake under an error's head."""
        said = []
        for line in after:
            if LOGGED.match(line):
                break
            said.append(line.strip())
        errors = [line for line in said if "error" in line.lower() and "***" not in line
                  and not CMAKE_HEAD.search(line)]
        vanished = any(VANISHED.search(line) for line in said)
        if not vanished or not all(VANISHED.search(line) for line in errors):
            self.problems.append(("the live build failed", errors[:8] or said[-8:]))

    def idle(self, frames: int = 3) -> bool:
        """Until the live build saw every file the lines changed and built it: two looks
        with no build, frames passing before each; whether that came before the last."""
        quiet = 0
        for _ in range(SETTLE_ROUNDS):
            time.sleep(SETTLE_S)
            self.frames(frames)
            quiet = 0 if self.building else quiet + 1
            if quiet == 2:
                return True
        return False

    def ends(self, within: float = QUIT_S) -> None:
        """Waits until it ended, or as long as a build may take where it says it waits for
        one of its own."""
        try:
            self.process.wait(within)
        except subprocess.TimeoutExpired:
            if not self.builds_on:
                raise
            self.process.wait(BUILD_S)

    def end(self, force: bool = False, within: float = QUIT_S) -> int:
        """Ends it, and gives its exit code: by quit, as a person does, which refuses while
        a node holds work; then, or at once with force, by quit force, which drops it, and
        has FORCE_S at least; and by a stop from outside where neither did, or where it
        takes no lines."""
        ways = [(lambda: self.type("quit"), within),
                (lambda: self.type("quit force"), max(within, FORCE_S))][force:]
        for way, wait in [*(ways if self.process.stdin else []),
                          (self.process.terminate, within)]:
            if not self.alive():
                break
            try:
                way()
                self.ends(wait)
            except (Ended, subprocess.TimeoutExpired):
                pass
        if self.alive():
            self.process.kill()
        self.process.wait()
        self.reader.join(LEFT_S)
        try:
            if self.process.stdin:
                self.process.stdin.close()
        except OSError:
            pass
        if self.file and not self.reader.is_alive():
            self.file.close()
        self.marked.cleanup()
        undrop("\n".join(self.dropped))
        return self.process.returncode


def warned(line: str) -> bool:
    """Whether the log gave the line as a warning. One that only quotes a warning, as a
    place a search found in a file that holds one, is no warning."""
    logged = LOGGED.match(line)
    return bool(logged) and f"{{{logged.group(1)}}}" == WARNING


def unmount(vulpen: str, folder: Path) -> None:
    """Takes the line of a view hosted from outside projects/ out of the build's
    mounted-views again (CMakeLists.txt), so a test leaves the build as it found it.
    vulpen drops a gone folder's line only as it next writes the file, and until then a
    Visual Studio build keeps the folder's project and fails on its gone files (C1083);
    the file changed, the next build configures anew."""
    mounts = Path(vulpen).resolve().parent / "mounted-views"
    if not mounts.is_file():
        return
    lines = mounts.read_text(encoding="utf-8").splitlines()
    kept = [line for line in lines if Path(line) != folder]
    if kept != lines:
        mounts.write_text("".join(f"{line}\n" for line in kept), encoding="utf-8",
                          newline="\n")


def problems(output: str) -> list[str]:
    return [line for line in output.splitlines() if PROBLEM.search(line)]


def matches(pattern: re.Pattern, output: str) -> list[str]:
    return [found.group(1) for line in output.splitlines() if (found := pattern.search(line))]


def display() -> bool:
    """Whether a window can open: Windows names no display, as its desktop always has
    one; elsewhere X or Wayland names it."""
    return os.name == "nt" or bool(os.environ.get("DISPLAY")
                                   or os.environ.get("WAYLAND_DISPLAY"))


def link_folder(link: Path, folder: Path) -> None:
    """Makes link a link to folder. Windows makes a symbolic link only for an
    administrator or in Developer Mode, but a junction, which leads to a folder alike,
    for anyone."""
    if os.name == "nt":
        import _winapi  # CPython's own way to a junction, as os makes none
        _winapi.CreateJunction(str(folder), str(link))
    else:
        link.symlink_to(folder, target_is_directory=True)
