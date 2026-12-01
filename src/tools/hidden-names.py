#!/usr/bin/env python3
"""Fail on a name that hides another as MSVC refuses it and GCC lets pass (RP01).

MSVC refuses a local variable, a parameter of a function with a body or of a lambda, or
a structured binding, named like a variable declared before it in its own namespace or
in any namespace around it, the global one included; an unnamed namespace's variables
count as its enclosing namespace's. GCC's and Clang's -Wshadow compare a local only with
the names of its own namespace, so a VP::bench local named like a VP variable, or like
one of a file's top-level unnamed namespace, builds on Linux and fails on Windows. This
reads every file the build compiles, but the vendored ones, with libclang, by MSVC's rule
as Compiler Explorer shows it: a catch's parameter, a lambda's init-capture and a local
named like a function or a type pass there, so they pass here. A template's body is read
whether or not a compile instantiates it, as MSVC refuses it wherever one does.

check.py quick runs it after the build, but on Windows, where MSVC refuses these itself.
Where libclang for Python (python3-clang) is not installed, it says so and checks nothing,
as the port-layout gate does. A compile libclang cannot read fails it, as the names there
would go unchecked.

Usage: python3 src/tools/hidden-names.py BUILD_DIR
"""
import argparse
import functools
import json
import os
import shlex
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

try:
    import clang.cindex as ci
except ImportError:  # main says so
    ci = None

ROOT = Path(__file__).resolve().parents[2]
VENDORED = ROOT / "src" / "external-libraries"
NAMES_OUTPUT = ("-o", "-MF", "-MT", "-MQ")  # each followed by a file the compile writes
# Words that compile or write rather than read, and GCC's own that clang refuses.
DROPPED = ("-c", "-MD", "-MMD", "-fno-gnu-unique")
FUNCTIONS = {"FUNCTION_DECL", "CXX_METHOD", "CONSTRUCTOR", "DESTRUCTOR",
             "CONVERSION_FUNCTION", "FUNCTION_TEMPLATE", "LAMBDA_EXPR"}
CLASSES = {"STRUCT_DECL", "CLASS_DECL", "UNION_DECL", "CLASS_TEMPLATE",
           "CLASS_TEMPLATE_PARTIAL_SPECIALIZATION"}


def system_includes(compiler: str) -> list[str]:
    """The compiler's include folders, which libclang does not find by itself, but those
    of its own intrinsics, which clang's headers stand in for."""
    said = subprocess.run([compiler, "-std=c++20", "-E", "-x", "c++", "-", "-v"], input="",
                          capture_output=True, text=True).stderr
    block = said.split("#include <...> search starts here:")[1].split("End of search list.")[0]
    return [line.strip() for line in block.splitlines()
            if line.strip() and "/lib/gcc/" not in line]


def words_of(entry: dict) -> list[str]:
    return entry.get("arguments") or shlex.split(entry["command"])


def source_of(entry: dict) -> Path:
    return Path(entry["directory"], entry["file"]).resolve()


def arguments(entry: dict, includes: list[str]) -> list[str]:
    """The compile's own flags, as libclang reads the file with them."""
    kept, skip = [], False
    for word in words_of(entry)[1:]:
        if skip or word in NAMES_OUTPUT:
            skip = not skip
        elif word not in DROPPED and Path(entry["directory"], word) != source_of(entry):
            kept.append(word)
    return [*kept, *(word for folder in includes for word in ("-isystem", folder)),
            "-Wno-everything"]


def kind_of(cursor) -> str | None:
    try:
        return cursor.kind.name
    except ValueError:  # a kind these bindings are older than
        return None


@functools.cache
def shown(file: str) -> tuple[str, bool]:
    """A file as a finding names it, and whether it is vendored."""
    path = Path(file).resolve()
    return ((path.relative_to(ROOT) if path.is_relative_to(ROOT) else path).as_posix(),
            VENDORED in path.parents)


def ours(cursor) -> bool:
    location = cursor.location
    return (location.file is not None and not location.is_in_system_header
            and not shown(location.file.name)[1])


def place(cursor) -> str:
    return f"{shown(cursor.location.file.name)[0]}:{cursor.location.line}"


def namespaces(cursor) -> tuple[str, ...]:
    """The named namespaces around a declaration, outermost first."""
    names, at = [], cursor.semantic_parent
    while at is not None and kind_of(at) != "TRANSLATION_UNIT":
        if kind_of(at) == "NAMESPACE" and at.spelling:
            names.append(at.spelling)
        at = at.semantic_parent
    return tuple(reversed(names))


def local(cursor, kind: str, parent) -> bool:
    """A variable declared in a body, but a catch's; a function's or a lambda's parameter,
    but one of a function type's; or a structured binding, which libclang shows as a
    declaration it does not name the kind of, inside the one of all its names."""
    if kind == "VAR_DECL":
        return kind_of(parent) != "CXX_CATCH_STMT"
    if kind == "PARM_DECL":
        return kind_of(parent) in FUNCTIONS
    return (kind == "UNEXPOSED_DECL" and kind_of(parent) == "UNEXPOSED_DECL"
            and parent.spelling.startswith("["))


def hidden(job: tuple[str, list[str]]) -> tuple[list[str], list[str]]:
    """What one compile declares that hides a variable as MSVC sees it, each named with the
    variable; and why libclang could not read the compile, if it could not."""
    source, words = job
    unit = ci.Index.create().parse(source, args=words)
    errors = [found.spelling for found in unit.diagnostics
              if found.severity >= ci.Diagnostic.Error]
    if errors:
        return [], [f"{shown(source)[0]}: libclang cannot read it: {errors[0]}"]
    variables: dict[str, list[tuple[tuple[str, ...], str]]] = {}
    found = []

    def walk(cursor, inside: str) -> None:
        """inside: namespace, class, body, or declaration, a function's with no body."""
        for child in cursor.get_children():
            kind = kind_of(child)
            if kind is None or not ours(child):
                continue
            if inside == "namespace" and kind == "VAR_DECL":
                variables.setdefault(child.spelling, []).append(
                    (namespaces(child), place(child)))
            elif inside == "body" and child.spelling and local(child, kind, cursor):
                around = namespaces(child)
                for outer, at in variables.get(child.spelling, []):
                    if around[:len(outer)] == outer:
                        found.append(f"{place(child)}:{child.location.column}: "
                                     f"{child.spelling} hides {'::'.join(outer)}::"
                                     f"{child.spelling}, at {at}")
                        break
            if kind in FUNCTIONS:
                walk(child, "body" if kind == "LAMBDA_EXPR" or child.is_definition()
                     else "declaration")
            elif kind in CLASSES:
                walk(child, "body" if inside == "body" else "class")
            else:
                walk(child, inside)

    walk(unit.cursor, "namespace")
    return found, []


def main(build: Path) -> int:
    if ci is None:
        print("hidden-names: libclang for Python (python3-clang) is not installed, so the "
              "names MSVC refuses go unchecked here")
        return 0
    entries = [entry for entry in json.loads((build / "compile_commands.json").read_text())
               if VENDORED not in source_of(entry).parents]
    includes = {compiler: system_includes(compiler)
                for compiler in {words_of(entry)[0] for entry in entries}}
    jobs = [(str(source_of(entry)), arguments(entry, includes[words_of(entry)[0]]))
            for entry in entries]
    with ProcessPoolExecutor(os.cpu_count()) as pool:
        results = list(pool.map(hidden, jobs))
    found = sorted({line for names, _ in results for line in names})
    unread = sorted(line for _, errors in results for line in errors)
    for line in [*unread, *found]:
        print(line)
    print(f"{len(entries)} files, {len(found)} names hidden as MSVC refuses them"
          + (f", {len(unread)} files libclang cannot read" if unread else ""))
    return 1 if found or unread else 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("build", type=Path, help="a build folder, as CMake exports its "
                        "compile commands there")
    sys.exit(main(parser.parse_args().build))
