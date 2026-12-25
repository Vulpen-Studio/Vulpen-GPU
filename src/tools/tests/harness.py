"""What the test scripts share: running vulpen as a user would, and reading what it said.

A run ends in a problem when anything prints a Vulkan validation message or a sanitizer
report (RVK00, A03), whatever else it checks.
"""
import os
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
EXAMPLES = ROOT / "projects"  # the example projects, wave and triangle
PROBLEM = re.compile(r"Validation (?:Error|Warning|Performance Warning):|runtime error:"
                     r"|ERROR: \w+Sanitizer|WARNING: ThreadSanitizer")
OUT = re.compile(r"\{out\} (.*)$")
DEVICE = re.compile(r"\{gpu\} runs on (.*)$")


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
