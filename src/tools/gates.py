#!/usr/bin/env python3
"""Run every gate in src/tools/gates/; any failing gate fails the build.

A gate that reads the build (its compile commands) takes the build folder; the build
passes it, and each gate gets the same arguments. With --view, each checks only that
view's folder, as that view's build runs them, so a rule a project breaks stops its own
build alone; without, they check src/.

Every build runs this, and most change nothing a gate reads, as a start of vulpen builds
what run.sh built a moment before. So the gates run only when a file they may read is not
as it was when they last passed with these arguments, which the build folder keeps, and
then side by side, as each only reads.

Usage: python3 src/tools/gates.py [BUILD_DIR] [--view FOLDER]
"""
import hashlib
import importlib.util
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GATES = Path(__file__).resolve().parent / "gates"
# What a gate may read, as each one's docstring says, every file under them with its time
# and size: the code, the pages the rules name and CI's workflows. Not what a run of
# vulpen writes in .vulpen/, nor Python's caches, which no gate reads.
READ = ("src", "projects", "docs/architecture", ".github/workflows")
UNREAD = (".vulpen", "__pycache__")


def stamp(path: str) -> str:
    try:
        stat = os.lstat(path)
        return f"{path} {stat.st_mtime_ns} {stat.st_size}"
    except OSError:  # gone since it was listed, as an editor's temporary file
        return f"{path} gone"


def fingerprint(arguments: list[str]) -> str:
    """The files a gate may read as they are now, by time and size, with the files beside
    run.sh; the build's compile commands by what they hold, as each configure writes them
    anew; and the compiler and libclang, whose headers port-layout reads the engine with."""
    lines = [sys.version, *arguments]
    view = [arguments[arguments.index("--view") + 1]] if "--view" in arguments else []
    for folder in [str(ROOT / name) for name in READ] + view:
        for top, folders, files in os.walk(folder):
            folders[:] = [name for name in folders if name not in UNREAD]
            lines += [stamp(os.path.join(top, name)) for name in folders + files]
    lines += [stamp(entry.path) for entry in os.scandir(ROOT) if entry.is_file()]
    commands = Path(arguments[0]) / "compile_commands.json"
    lines.append(hashlib.sha256(commands.read_bytes() if commands.is_file() else b"").hexdigest())
    clang = importlib.util.find_spec("clang")
    lines += [stamp(os.path.realpath(tool))
              for tool in (shutil.which("g++"), clang and clang.origin) if tool]
    return hashlib.sha256("\n".join(lines).encode()).hexdigest()


def main() -> None:
    gates = sorted(GATES.glob("*.py"))
    if not gates:  # a moved or emptied folder must not pass as "all green"
        sys.exit(f"no gates in {GATES}")
    arguments = sys.argv[1:]
    built = bool(arguments) and not arguments[0].startswith("--")
    passed = (Path(arguments[0]) / "gates-passed" /
              hashlib.sha256(" ".join(arguments).encode()).hexdigest()[:16]) if built else None
    # Read before the gates run, so a file saved while they run runs them again next time.
    now = fingerprint(arguments) if built else ""
    if passed and passed.is_file() and passed.read_text(encoding="utf-8") == now:
        return
    # Every gate runs, so one build reports every broken rule, not only the first, and
    # what each said shows in their order.
    with ThreadPoolExecutor(len(gates)) as pool:
        ran = list(pool.map(lambda gate: subprocess.run(
            [sys.executable, gate, *arguments], stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, encoding="utf-8", errors="replace"), gates))
    for each in ran:
        sys.stdout.write(each.stdout)
    failed = [gate.stem for gate, each in zip(gates, ran) if each.returncode != 0]
    if failed:
        sys.exit(f"gates failed: {', '.join(failed)}")
    if passed:
        passed.parent.mkdir(exist_ok=True)
        passed.write_text(now, encoding="utf-8")


if __name__ == "__main__":
    main()
