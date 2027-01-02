#!/usr/bin/env python3
"""Fail when a line the code sends names a command nothing registers, or holds a path
that did not go through quoted (A02, V06, RV05).

A part reaches another only by command lines, so a command's words are the contract
between them (RV05). A line sent by literal, or a line in a line file a part runs, whose
words no registered usage begins with, would be refused only when it runs, in a run that
happens to take that path. This finds it at build instead:

- the usages: every usage a command registers, read from the code as a usage literal
  followed by its help, as node.command, the engine's add and the edit tables write
  them (RV04), or as a constant passed to node.command;
- the lines: every .send, .send_typed and .send_piped of a literal, a std::format of
  one, or a constant, in C++; and every line of a part's line file (.log beside an app's
  view, which its parts run). A placeholder it cannot read stands for any words, and a
  line whose first word is one is passed over, as its command is not known here.

A line's literal words must agree with a usage's literal words where both have them: a
usage's <value> takes any word, and a line's literal words past a usage's own words are
its arguments.

A path in a line is one word only in quotes where it holds a blank, and the command
port takes the quotes off the words its usage calls a file, a path, a folder, a project
or a recipe (Commands.cpp's takes_path). So a std::format whose text reads as a line of
a usage fills such a word by VP::quoted(...) or by a name its file assigns from one,
with nothing but a literal beside it, as an optional word before it: a path sent bare
is refused as a word too many, but only in a tree whose folders hold a blank (F-374 to
F-378, F-393).

With --view FOLDER it checks the lines in that view's folder against the usages of
src/runtime and the view, as a view runs on the library and the engine; without, the
lines and usages of src/runtime alone, as each project's own build checks its folder
(gates.py), so a file in a person's project never stops the start.

Usage: python3 src/tools/gates/sent-lines.py [BUILD_DIR] [--view FOLDER]
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
RUNTIME = ROOT / "src" / "runtime"
CODE = (".cpp", ".h")
LINE_FILES = (".log",)
ANY = "\0"  # a word the gate cannot read, which matches any

COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)
LITERAL = r'"(?:[^"\\\n]|\\.)*"'
# A usage literal and the help after it: the help has a space, as a sentence does, so a
# pair of plain words, as {"chats", "own"}, is no usage.
USAGE = re.compile(rf'({LITERAL})\s*,\s*"[^"\n]* [^"\n]*"')
CONSTANT = re.compile(
    rf"constexpr\s+(?:std::string_view|char|auto|const\s+char\s*\*)\s+(\w+)\s*=\s*"
    rf"({LITERAL}|'(?:[^'\\]|\\.)')\s*;")
REGISTERED = re.compile(r"\bcommand\(\s*(\w+)\s*,")
SENT = re.compile(r"\.send(?:_typed|_piped)?\(\s*")
WORD = re.compile(r"^[a-z][a-z0-9+=.#/-]*$")
FORMAT = re.compile(r"std::format\(\s*")
HOLE = re.compile(r"\{[^{}]*\}")
# The usage words the command port takes the quotes off, as Commands.cpp's takes_path.
PATHS = ("file", "path", "folder", "project", "recipe")


def unquote(literal: str) -> str:
    body = literal[1:-1]
    return bytes(body, "utf-8").decode("unicode_escape") if "\\" in body else body


def constants(text: str) -> dict[str, str]:
    return {name: unquote(value) for name, value in CONSTANT.findall(text)}


def usage_words(usage: str) -> list[str] | None:
    """A usage's words, each a literal word or ANY for <value> and [optional]; None for
    a literal that reads as no usage."""
    words = usage.split()
    if not words or not WORD.match(words[0]):
        return None
    return [word if WORD.match(word) else ANY for word in words]


def usages_in(text: str) -> list[list[str]]:
    code = COMMENT.sub(" ", text)
    found = [unquote(literal) for literal in USAGE.findall(code)]
    known = constants(code)
    found += [known[name] for name in REGISTERED.findall(code) if name in known]
    return [words for usage in found if (words := usage_words(usage))]


def call_arguments(code: str, at: int) -> list[str]:
    """The top-level arguments of the call whose ( ends just before at."""
    depth, start, parts, quote = 0, at, [], ""
    for index in range(at, len(code)):
        char = code[index]
        if quote:
            if char == "\\":
                continue
            if char == quote and code[index - 1] != "\\":
                quote = ""
        elif char in "\"'":
            quote = char
        elif char in "([{":
            depth += 1
        elif char in ")]}":
            if depth == 0:
                parts.append(code[start:index].strip())
                return parts
            depth -= 1
        elif char == "," and depth == 0:
            parts.append(code[start:index].strip())
            start = index + 1
    return parts


def text_of(argument: str, known: dict[str, str]) -> str:
    """What an argument reads as: a literal's text, a constant's, or ANY."""
    argument = argument.strip()
    if re.fullmatch(LITERAL, argument):
        return unquote(argument)
    if re.fullmatch(r"(?:std::string(?:_view)?\()?(\w+)\)?", argument):
        name = re.fullmatch(r"(?:std::string(?:_view)?\()?(\w+)\)?", argument).group(1)
        return known.get(name, ANY)
    return ANY


def formatted(arguments: list[str], known: dict[str, str]) -> str:
    """A std::format's text, each {} the argument's text where it reads as one."""
    pattern = unquote(arguments[0])
    values = [text_of(argument, known) for argument in arguments[1:]]
    out, index = [], 0
    for piece in re.split(r"(\{[^{}]*\})", pattern):
        if re.fullmatch(r"\{\d*(?::[^{}]*)?\}", piece):
            number = re.match(r"\{(\d*)", piece).group(1)
            at = int(number) if number else index
            index += 1
            out.append(values[at] if at < len(values) else ANY)
        else:
            out.append(piece.replace("{{", "{").replace("}}", "}"))
    return "".join(out)


def sent_in(text: str) -> list[tuple[int, str]]:
    """Each line a file sends that reads as text, with its line number."""
    code = COMMENT.sub(lambda match: re.sub(r"[^\n]", " ", match.group()), text)
    known = constants(code)
    lines = []
    for match in SENT.finditer(code):
        arguments = call_arguments(code, match.end())
        if not arguments:
            continue
        first = arguments[0]
        inner = re.fullmatch(r"std::format\((.*)\)", first, re.S)
        if inner:
            parts = call_arguments(inner.group(1) + ")", 0)
            if parts and re.fullmatch(LITERAL, parts[0]):
                line = formatted(parts, known)
            else:
                continue
        else:
            line = text_of(first, known)
        if line != ANY:
            lines.append((code.count("\n", 0, match.start()) + 1, line))
    return lines


def line_words(line: str) -> list[str]:
    """A sent line's words, a view's address before them left out, each word with a
    placeholder in it ANY."""
    line = re.sub(r"\{[^{}]*\}", ANY, line)
    words = line.split()
    if words and words[0].endswith(":"):  # a view's address, as ide: or {}:
        words = words[1:]
    return [ANY if ANY in word or not word.isprintable() else word for word in words]


def agrees(line: list[str], usage: list[str]) -> bool:
    for said, wanted in zip(line, usage):
        if said == ANY or wanted == ANY:
            # Past a placeholder, the words may be any number: the rest is values.
            return True
        if said != wanted:
            return False
    return len(line) >= len([word for word in usage if word != ANY]) or ANY in usage


def usages_written(text: str) -> list[list[str]]:
    """Each usage's words as written, its placeholders too."""
    code = COMMENT.sub(" ", text)
    found = [unquote(literal) for literal in USAGE.findall(code)]
    known = constants(code)
    found += [known[name] for name in REGISTERED.findall(code) if name in known]
    return [usage.split() for usage in found if usage_words(usage)]


def usage_of(words: list[str], usages: list[list[str]]) -> tuple[list[str], int] | None:
    """The usage whose literal words a line starts with, the longest such start, and how
    many they are."""
    best = None
    for usage in usages:
        head = next((at for at, word in enumerate(usage) if not WORD.match(word)),
                    len(usage))
        if words[:head] == usage[:head] and (best is None or head > best[1]):
            best = (usage, head)
    return best


def bare_paths(text: str, usages: list[list[str]]) -> list[tuple[int, str]]:
    """Each std::format of a line that fills a path's word with what did not go through
    quoted, with its line number: the format's text and what fills the word."""
    code = COMMENT.sub(lambda match: re.sub(r"[^\n]", " ", match.group()), text)
    quoted = set(re.findall(r"\b(\w+)\s*=\s*(?:VP::)?quoted\(", code))
    found = []
    for match in FORMAT.finditer(code):
        parts = call_arguments(code, match.end())
        if not parts or not re.fullmatch(LITERAL, parts[0]):
            continue
        pattern = unquote(parts[0])
        words = pattern.split()
        filled = 1
        if words and words[0].endswith(":"):  # a view's address, as ide: or {}:
            filled += len(HOLE.findall(words[0]))
            words = words[1:]
        usage = usage_of(words, usages) if words and WORD.match(words[0]) else None
        if not usage:
            continue
        kinds = [re.sub(r"[\[\]<>.]", "", word) for word in usage[0][usage[1]:]]
        for at, word in enumerate(words[usage[1]:]):
            holes = HOLE.findall(word)
            kind = kinds[min(at, len(kinds) - 1)] if kinds else ""
            for _ in holes:
                value = parts[filled] if filled < len(parts) else ""
                filled += 1
                # A literal, or one of two a condition picks, as "force " or "".
                literal = re.fullmatch(rf"(?:.*\?\s*)?{LITERAL}(?:\s*:\s*{LITERAL})?",
                                       value, re.S)
                kept = "quoted(" in value or value in quoted
                if kind in PATHS and not (literal or (kept and not HOLE.sub("", word))):
                    found.append((code.count("\n", 0, match.start()) + 1,
                                  f"`{pattern}` fills <{kind}> with {' '.join(value.split())}"))
    return found


def files_under(folders: list[Path], kinds: tuple[str, ...]) -> list[Path]:
    return sorted(file for folder in folders if folder.is_dir()
                  for file in folder.rglob("*") if file.suffix in kinds and file.is_file()
                  and ".vulpen" not in file.parts and "out" not in file.parts)


def problems(senders: list[Path], usages: list[list[str]]) -> list[str]:
    heads = {usage[0] for usage in usages}
    found = []
    for file in senders:
        text = file.read_text(encoding="utf-8", errors="replace")
        if file.suffix in CODE:
            lines = sent_in(text)
        else:
            lines = [(number, line) for number, line in enumerate(text.splitlines(), 1)
                     if line.strip() and not line.lstrip().startswith("#")]
        for number, line in lines:
            words = line_words(line)
            if not words or words[0] == ANY:
                continue
            if not any(agrees(words, usage) for usage in usages):
                why = "no command" if words[0] not in heads else "no usage of it"
                found.append(f"{file.relative_to(ROOT).as_posix() if ROOT in file.parents else file}"
                             f":{number}: sends `{line.strip()}`, which {why} takes")
    return found


def main() -> None:
    view = (Path(sys.argv[sys.argv.index("--view") + 1]).resolve()
            if "--view" in sys.argv else None)
    readers = [RUNTIME] + ([view] if view else [])
    usages = [usage for file in files_under(readers, CODE)
              for usage in usages_in(file.read_text(encoding="utf-8", errors="replace"))]
    senders = files_under([view] if view else [RUNTIME], CODE + LINE_FILES)
    if found := problems(senders, usages):
        sys.exit("lines no command takes, refused only once they run:\n  "
                 + "\n  ".join(found) + "\n  (A02, V06, RV05)")
    written = [usage for file in files_under(readers, CODE)
               for usage in usages_written(file.read_text(encoding="utf-8",
                                                           errors="replace"))]
    bare = [f"{file.relative_to(ROOT).as_posix() if ROOT in file.parents else file}:"
            f"{number}: {what}"
            for file in senders if file.suffix in CODE
            for number, what in bare_paths(
                file.read_text(encoding="utf-8", errors="replace"), written)]
    if bare:
        sys.exit("paths a line holds bare, refused once a folder's name holds a blank; "
                 "VP::quoted keeps each one word:\n  " + "\n  ".join(bare)
                 + "\n  (A02, V06)")


if __name__ == "__main__":
    main()
