#!/usr/bin/env python3
"""Fail when an exported view does not build on its own, or prints other than its golden.

src/runtime/cmake/export.cmake exports the wave example into a temporary folder and builds
it there, as a person does for a system its players use: configure, build and install
from the exported folder alone, which holds no tools, no library and no other project.
The installed program, started with no manifest from another folder, must find its view
beside it and print wave's golden, as tests/golden.py holds vulpen to it, bit for bit on
the device that made it and within its tolerance on any other: as tested in vulpen, so
it runs exported (C01).

Usage: python3 src/tools/tests/export.py CMAKE
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import golden
from harness import DEVICE, EXAMPLES, OUT, ROOT, matches, problems, run

SCRIPT = ROOT / "src" / "runtime" / "cmake" / "export.cmake"
PRESET = "windows-x64" if os.name == "nt" else "linux-x64"
BUILD_TIMEOUT_S = 900  # a configure and a whole build, where no cache holds its objects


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


def main() -> int:
    golden_device, tolerance, expected = golden.read()
    with tempfile.TemporaryDirectory() as folder:
        program, why = exported(Path(folder))
        if program is None:
            print(why)
            return 1
        found = []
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
    for problem in found:
        print(problem)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
