#!/usr/bin/env python3
"""Fail when an exported view does not build on its own, or prints other than its golden.

src/runtime/cmake/export.cmake exports the wave example into a temporary folder and builds
it there, as a person does for a system its players use: configure, build and install
from the exported folder alone, which holds no tools, no library and no other project.
What it installs for players must hold none of the view's code, no C++, header or shader
source, contracts/ or shared/, as the SPIR-V and a mark for each C++ file stand for them,
and none of the program's symbols, which the build keeps to read a crash log by (RC09):
on Linux the program goes stripped, its symbols in wave.debug; on Windows they are in
wave.pdb, which the program names by the file's name alone, and the program needs none
of Microsoft's C++ runtime, which a player's PC may lack. Beside the program lie
Vulpen's LICENSE and NOTICE, as the Apache License asks. The installed program,
started with no manifest from another folder, must find its view beside it and print
wave's golden, as tests/golden.py holds vulpen to it, bit for bit on
the device that made it and within its tolerance on any other: as tested in vulpen, so
it runs exported (C01).

Then, where XDG_DATA_HOME, or APPDATA on Windows, names the player's folder, a run that
edits the view and saves it must leave what it ships as it was, and write the player's
own copy there, the edit in it and the shipped comments kept, with its log in that
folder's logs/ (RC09).

Usage: python3 src/tools/tests/export.py CMAKE [--build-only]
  --build-only  export, build and check what players get, but run nothing: for a machine
                with no Vulkan driver, as CI's Windows runner
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import golden
from harness import DEVICE, EXAMPLES, OUT, ROOT, environment, matches, problems, run

SCRIPT = ROOT / "src" / "runtime" / "cmake" / "export.cmake"
WINDOWS = os.name == "nt"
PRESET = "windows-x64" if WINDOWS else "linux-x64"
PROGRAM = "wave.exe" if WINDOWS else "wave"
SYMBOLS = "wave.pdb" if WINDOWS else "wave.debug"
BUILD_TIMEOUT_S = 900  # a configure and a whole build, where no cache holds its objects
EDIT = "node set probe invocations=8 param=step=128 param=every=30 log=info"
CODE = (".cpp", ".h", ".hpp", ".inl", ".glsl", ".comp", ".vert", ".tesc", ".tese", ".geom",
        ".frag")
EDITED = "param       = every=30"
# The DLLs of Microsoft's Visual C++ Redistributable, which a player's PC may not have
# installed, so the export links that runtime into the program instead.
REDISTRIBUTABLE = re.compile(r"msvcp|vcruntime|concrt|vccorlib|vcomp", re.IGNORECASE)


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
    return to / "run" / PRESET / PROGRAM, ""


def without_code(program: Path) -> list[str]:
    """What of the view's code or the program's symbols reached its players, and whether
    the build kept the symbols."""
    shipped = program.parent
    found = [f"its players get the view's code or the program's symbols: "
             f"{path.relative_to(shipped)}"
             for path in sorted(shipped.rglob("*"))
             if path.suffix in CODE + (".pdb", ".debug")
             or path.name in ("contracts", "shared")]
    if not (shipped.parent.parent / "out" / "build" / PRESET / SYMBOLS).exists():
        found.append(f"the program's symbols are not kept in the build as {SYMBOLS}")
    return found


def with_notices(program: Path) -> list[str]:
    """Which of Vulpen's LICENSE and NOTICE its players miss beside the program, or get
    otherwise than the repository holds them."""
    return [f"its players get no {name} beside the program as the repository holds it"
            for name in ("LICENSE", "NOTICE")
            if not (program.parent / name).is_file()
            or (program.parent / name).read_bytes() != (ROOT / name).read_bytes()]


def windows_program(image: bytes) -> tuple[list[str], str]:
    """The DLLs a 64-bit Windows program imports, and the .pdb its debug directory
    names, read where the PE format puts them."""
    def word(at: int, size: int = 4) -> int:
        return int.from_bytes(image[at:at + size], "little")

    header = word(0x3c)
    sections = header + 24 + word(header + 20, 2)  # right after the optional header
    directories = header + 24 + 112  # where a 64-bit optional header lists them

    def offset(address: int) -> int:
        """Where in the file the section holding an address keeps it."""
        for section in range(sections, sections + 40 * word(header + 6, 2), 40):
            start = word(section + 12)
            if start <= address < start + max(word(section + 8), word(section + 16)):
                return address - start + word(section + 20)
        raise ValueError(f"no section of the program holds {address:#x}")

    def text(at: int) -> str:
        return image[at:image.index(b"\0", at)].decode(errors="replace")

    imported = []
    entry = offset(word(directories + 8))  # the import directory, the second listed
    while word(entry + 12):
        imported.append(text(offset(word(entry + 12))))
        entry += 20
    pdb = ""
    debug = word(directories + 48)  # the debug directory, the seventh listed
    first = offset(debug) if debug else 0
    for entry in range(first, first + word(directories + 52), 28):
        raw = word(entry + 24)
        if word(entry + 12) == 2 and image[raw:raw + 4] == b"RSDS":  # CodeView's record
            pdb = text(raw + 24)
    return imported, pdb


def starts_anywhere(program: Path) -> list[str]:
    """What a Windows program needs that a player's PC may lack, and whether it names its
    symbols by the file's name alone, not by the folder on the builder's disk."""
    imported, pdb = windows_program(program.read_bytes())
    found = [f"the program needs {dll}, of Microsoft's Visual C++ Redistributable, which "
             f"a player's PC may lack" for dll in imported if REDISTRIBUTABLE.match(dll)]
    if pdb != SYMBOLS:
        found.append(f"the program names its symbols as {pdb or 'nothing'}, not {SYMBOLS}")
    return found


def printed(program: Path) -> list[str]:
    """Where the exported wave printed other than its golden, from each first frame."""
    golden_device, tolerance, expected = golden.read()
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
    return found


def kept_apart(program: Path, folder: Path) -> list[str]:
    """What went wrong with the player's files, run with a folder of their own."""
    data = folder / "data"
    script = folder / "save.txt"
    script.write_text(f"{EDIT}\nview save\n")
    shipped = program.parent / "views" / "wave" / "view.vlp"
    before = shipped.read_bytes()
    env = environment()
    env["APPDATA" if WINDOWS else "XDG_DATA_HOME"] = str(data)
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
    if len(sys.argv) < 2 or sys.argv[2:] not in ([], ["--build-only"]):
        print(__doc__.split("Usage: ")[1])
        return 2
    # Windows deletes no file another process holds open, as a virus scan may a program
    # just built, and a test that passed must not fail on its cleanup.
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        program, why = exported(Path(folder))
        if program is None:
            print(why)
            return 1
        found = without_code(program) + with_notices(program)
        if WINDOWS:
            found += starts_anywhere(program)
        if "--build-only" not in sys.argv:
            found += printed(program) + kept_apart(program, Path(folder))
    for problem in found:
        print(problem)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
