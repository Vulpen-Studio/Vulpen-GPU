#!/usr/bin/env python3
"""Fail when an exported view does not build on its own, or prints other than its golden.

src/runtime/cmake/export.cmake exports the wave example into a temporary folder and builds
it there, as a person does for a system its players use: configure, build and install
from the exported folder alone, which holds no tools, no library and no other project.
What it installs for players must hold none of the view's code, no C++, header or shader
source, contracts/ or shared/, as the SPIR-V and a mark for each C++ file stand for them;
on Linux its program goes stripped, its symbols kept in the build. The installed program,
started with no manifest from another folder, must find its view beside it and print
wave's golden, as tests/golden.py holds vulpen to it, bit for bit on
the device that made it and within its tolerance on any other: as tested in vulpen, so
it runs exported (C01).

Then, on Linux, where XDG_DATA_HOME names the player's folder, a run that edits the view
and saves it must leave what it ships as it was, and write the player's own copy there,
the edit in it and the shipped comments kept, with its log in that folder's logs/ (RC09).

Usage: python3 src/tools/tests/export.py CMAKE
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import golden
from harness import DEVICE, EXAMPLES, OUT, ROOT, environment, matches, problems, run

SCRIPT = ROOT / "src" / "runtime" / "cmake" / "export.cmake"
PRESET = "windows-x64" if os.name == "nt" else "linux-x64"
BUILD_TIMEOUT_S = 900  # a configure and a whole build, where no cache holds its objects
EDIT = "node set probe invocations=8 param=step=128 param=every=30 log=info"
CODE = (".cpp", ".h", ".hpp", ".inl", ".glsl", ".comp", ".vert", ".tesc", ".tese", ".geom",
        ".frag")
EDITED = "param       = every=30"


def exported(folder: Path) -> tuple[Path | None, str]:
    """The installed program, or none and why."""
    to = folder / "wave-export"
    result = folder / "result.txt"
    done = subprocess.run([sys.argv[1], f"-DVIEW={EXAMPLES / 'wave'}", f"-DTO={to}",
                           "-DBUILD=ON", f"-DRESULT={result}", "-P", str(SCRIPT)],
                          capture_output=True, text=True, errors="replace",
                          timeout=BUILD_TIMEOUT_S)
    said = result.read_text(errors="replace") if result.exists() else ""
    if done.returncode != 0 or not said.startswith("exported"):
        built = to / "build.log"
        log = built.read_text(errors="replace")[-4000:] if built.exists() else ""
        return None, f"the export failed: {said}{done.stdout}{done.stderr}\n{log}"
    return to / "run" / PRESET / "wave", ""


def without_code(program: Path) -> list[str]:
    """What of the view's code reached its players, and where the symbols went."""
    shipped = program.parent
    found = [f"its players get the view's code: {path.relative_to(shipped)}"
             for path in sorted(shipped.rglob("*"))
             if path.suffix in CODE or path.name in ("contracts", "shared")]
    if os.name != "nt" and not (shipped.parent.parent / "out" / "build" / PRESET /
                                "wave.debug").exists():
        found.append("the program's symbols are not kept in the build as wave.debug")
    return found


def kept_apart(program: Path, folder: Path) -> list[str]:
    """What went wrong with the player's files, run with a folder of their own."""
    data = folder / "data"
    script = folder / "save.txt"
    script.write_text(f"{EDIT}\nview save\n")
    shipped = program.parent / "views" / "wave" / "view.vlp"
    before = shipped.read_bytes()
    env = environment()
    env["XDG_DATA_HOME"] = str(data)
    code, output = run(str(program), ["--frames", 10, "--size", "64x64", "--source", script],
                       env=env)
    found = [] if code == 0 and not problems(output) else [
        f"the exported wave that saved ended with exit {code}:\n{output}"]
    if shipped.read_bytes() != before:
        found.append(f"view save wrote over what the export ships, {shipped}")
    kept = data / "wave" / "view.vlp"
    held = kept.read_text(errors="replace") if kept.exists() else ""
    if EDITED not in held or not held.startswith(before.decode(errors="replace")[:40]):
        found.append(f"the player's copy {kept} lacks the edit or the shipped comments:\n{held}")
    logs = sorted((data / "wave" / "logs").glob("run-*.log"))
    if not logs or "{run} vulpen" not in logs[-1].read_text(errors="replace"):
        found.append(f"no run log in {data / 'wave' / 'logs'}")
    return found


def main() -> int:
    golden_device, tolerance, expected = golden.read()
    with tempfile.TemporaryDirectory() as folder:
        program, why = exported(Path(folder))
        if program is None:
            print(why)
            return 1
        found = without_code(program)
        for first in golden.FIRST_FRAMES:
            code, output = run(str(program), ["--frames", golden.FRAMES, "--fps", 0,
                                              "--log", "info", "--first-frame", first])
            if code != 0 or problems(output):
                found.append(f"the exported wave from frame {first} ended with exit "
                             f"{code}:\n{output}")
                continue
            device, got = matches(DEVICE, output)[0], matches(OUT, output)
            want = expected.get(first, [])
            same = want == got if device == golden_device else (
                len(want) == len(got) and all(map(golden.close, want, got,
                                                  [tolerance] * len(got))))
            if not same:
                found.append(f"the exported wave from frame {first} printed\n"
                             + "\n".join(got) + "\nbut its golden is\n" + "\n".join(want))
        if os.name != "nt":
            found += kept_apart(program, Path(folder))
    for problem in found:
        print(problem)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
