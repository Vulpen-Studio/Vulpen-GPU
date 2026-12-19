#!/usr/bin/env python3
"""Fail when a card of Claude's map names what its header does not declare (C02, A02).

Every ai turn hands Claude src/tools/claude/skills/vulpen-live/composing.md, whose cards
list what a node's code may use: a section headed `## <language>: what <file> gives`,
the file from src/. A model writes the names a card gives it, so a name the header lost
or renamed becomes code that fails to build, in every answer that uses it. Here each
name a card quotes in backticks must stand as a word in its header, in the starters new
writes, which build as they are, or in a file the card names by its path from the top,
as an example: a function, macro or type before ( or <, a member after a dot, and each
CamelCase type or VP_ macro. A quoted path, with a /, holds no names.

Usage: python3 src/tools/gates/claude-cards.py [BUILD_DIR] [--view FOLDER]
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
MAP = ROOT / "src" / "tools" / "claude" / "skills" / "vulpen-live" / "composing.md"
STARTERS = ROOT / "src" / "runtime" / "recipes" / "vulpen" / "library" / "parts" / "files" / "start"
CARD = re.compile(r"^## [^:\n]+: what (\S+) gives\n(.*?)(?=^## |\Z)", re.M | re.S)
QUOTED = re.compile(r"`([^`\n]+)`")
NAME = re.compile(r"(?<=\.)[A-Za-z_]\w*|[A-Za-z_]\w*(?=[(<])|\b(?:[A-Z][a-z]\w*|VP_\w+)")
PATH = re.compile(r"[\w.-]+(?:/[\w.-]+)+\.\w+")


def unknown(header: Path, card: str) -> list[str]:
    """The names the card quotes that neither its header, a starter nor a file it names
    holds."""
    sources = [header, *sorted(STARTERS.iterdir()),
               *[ROOT / path for path in PATH.findall(card) if (ROOT / path).is_file()]]
    known = "".join(source.read_text(encoding="utf-8") for source in sources)
    names = {name for span in QUOTED.findall(card) if "/" not in span
             for name in NAME.findall(span)}
    return sorted(name for name in names if not re.search(rf"\b{re.escape(name)}\b", known))


def main() -> None:
    if "--view" in sys.argv or not MAP.is_file():
        return  # the map is the bridge's, in no view
    cards = CARD.findall(MAP.read_text(encoding="utf-8"))
    found = []
    for file, card in cards:
        header = ROOT / "src" / file
        if not header.is_file():
            found.append(f"its card for {file} names a file src/ lacks")
        elif names := unknown(header, card):
            found.append(f"its card for {file} names {', '.join(names)}, which neither "
                         f"{file} nor a starter declares: say what the header says")
    if not cards:
        found.append("it holds no card, a section headed ## <language>: what <file> gives")
    if found:
        sys.exit(f"{MAP.relative_to(ROOT)}:\n  " + "\n  ".join(found) + "\n  (C02, A02)")


if __name__ == "__main__":
    main()
