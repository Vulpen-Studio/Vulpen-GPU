#!/usr/bin/env python3
"""Fail when the code in src/ or projects/ breaks a rule a text search can check:

- RC03: ownership is std::unique_ptr or by value, so no std::shared_ptr, and no naked new
  or delete;
- RA01: OS APIs and OS conditionals live only in the platform files, so no other file
  includes a header beyond the standard library, Vulkan, glm, VMA, stb_truetype,
  stb_image and stb_image_write, or tests for an OS;
- RA04: only the platform files write or move a file, so every save goes through
  Files::save, which writes a temp file and renames it over the old one. A run killed
  mid-save then leaves the old file or the new one; a kill rarely lands inside a small
  file's write, so a test that kills runs would pass an unsafe save;
- C01: only the platform files read a clock or make a random device, so the engine takes
  the time through Clocks, by name. Time and chance are inputs no replay holds: read
  where they are needed, nothing says which code leans on them, and one such read in
  what a replay compares makes two runs differ with no line to point at. Engine code
  alone, the files of src/baseclasses/ and src/runtime/ outside the recipes: a node asks
  its frame for the frame's time, and the tools time what they test;
- RV05: a C++ contract, a header in a contracts/ folder, opens namespace VP_VIEW, by
  itself or by VP_BOTH_BEGIN when GLSL includes it too, which the build names per view,
  so two views' copies of it stay two types in one release binary; without it the linker
  keeps one definition for both (live code, rule 1);
- RA03: a contract both languages include holds no bool. C++ writes it as one byte and a
  shader reads four, yet a struct of a bool and a float is eight bytes to both, so the
  loader's check of the size passes it; every other member the two lay out unlike makes
  the struct another size, which the loader refuses;
- RV09: shared code, a header or its .cpp in a shared/ folder, opens the unnamed
  namespace, so each part that includes it holds its own copy, and two views' copies
  never become one definition in a release binary;
- RC05: a comment cites principles and requirements, never a plan's row or step, which
  points at nothing once the plan is done. Each ID in parentheses in a comment of the
  C++, the shaders or the node template is one principles.md or requirements.md defines.
  An app's own page, a principles.md beside its view.vlp, ranks below both, so only
  the tests and the bench under src/tools/ cite its IDs, which the engine and the
  library never lean on. The page defines no ID the two pages do, cites only theirs and
  those of the app pages it links to, the apps it is built on, and no two pages link
  each other round, so each ranks below the pages it builds on.
- RC08: no comment there runs past 15 lines, so a class's comment stays what the class is
  for, and what the code does is said where it does it, rather than growing a clause
  with each feature (C07).
- CPP12: a C++ file or a shader past 1200 lines says why at its top, naming CPP12 in
  its first comment, so a file that grows past what one reads whole is split or kept so
  on purpose, when it crosses the line rather than when someone counts. So does a class
  whose methods are defined in several .cpp files of a folder past 1200 lines together,
  in the header there that declares it, else in one of its files: split over files
  each under the line, it is still more than one reads whole, and a file's note on why
  it was split off says nothing of the whole.
- RP01: no name is one MSVC reads as a keyword. With Microsoft's extensions on, as they
  are by default, `_leave`, `_try` and their kin mean `__leave` and `__try`, so a member
  spelled so builds on Linux and fails on Windows alone, where no one sees it before a
  push.

Comments and string literals are left out of every other rule, so prose and log text
never trip one.

With --view FOLDER it checks that view's folder alone, as the view's own build runs it,
so a project's mistake stops that project's build; without, src/.

Usage: python3 src/tools/gates/code-rules.py [BUILD_DIR] [--view FOLDER]
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SOURCE = ROOT / "src"
VENDORED = SOURCE / "external-libraries"  # not our code, so not our rules
PLATFORM = {"src/baseclasses/Platform.h", "src/baseclasses/Platform.cpp",
            "src/baseclasses/PlatformDesktop.cpp"}
# What any file may include; the include map says which files do.
LIBRARIES = ("vulkan/", "glm/", "vk_mem_alloc.h", "stb_truetype.h", "stb_image.h",
             "stb_image_write.h", "tiny_obj_loader.h", "sokol_audio.h")

# Raw strings first: their text may hold quotes.
LITERALS = re.compile(r'R"([^(\s]*)\(.*?\)\1"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\''
                      r"|//[^\n]*|/\*.*?\*/", re.DOTALL)
SHARED = re.compile(r"\b(?:shared_ptr|make_shared)\b")
NEW_OR_DELETE = re.compile(r"\b(?:new|delete)\b")
INCLUDE = re.compile(r"^\s*#\s*include\s*<([^>]+)>", re.MULTILINE)
OS_TESTS = re.compile(r"\b(?:_WIN32|_WIN64|__linux__|__APPLE__|__unix__|__ANDROID__)\b")
# The engine's own code, which the recipes build on and are no part of.
ENGINE = ("src/baseclasses/", "src/runtime/", "src/main.cpp")
RECIPES = "src/runtime/recipes/"
# A clock read, whatever the clock or the name it goes by, as Clock::now(), the C
# library's, and chance: a random device, or the C library's numbers.
UNREPLAYED = re.compile(r"\b(?:\w+::)+now(?=\s*\()|\b(?:std::)?time(?=\s*\(\s*(?:nullptr|NULL|0)"
                        r"\s*\))|\brandom_device\b|\b(?:std::)?s?rand(?=\s*\()")
CONTRACTS = "contracts"
# VP_BOTH_BEGIN opens it for a contract both languages include (baseclasses/Both.h).
VIEW_NAMESPACE = re.compile(r"\bnamespace\s+VP_VIEW\b|^\s*VP_BOTH_BEGIN\b", re.M)
# What such a contract holds, between its two marks, wherever in a row the closing one
# stands, or to the file's end without one, and the member C++ and a shader give unlike
# bytes in a struct of one size.
BOTH_BODY = re.compile(r"^\s*VP_BOTH_BEGIN\b(.*?)(?:\bVP_BOTH_END\b|\Z)", re.M | re.S)
BOOL = re.compile(r"\bbool\b")
STRUCT = re.compile(r"\bstruct\s+(\w+)\s*\{")
# A row that gives one language other text than the other, so the one contract is two,
# of one name and, where the members only change places, of one size.
CONDITIONAL = re.compile(r"^[ \t]*#[ \t]*(?:if|ifdef|ifndef|else|elif|elifdef|elifndef)\b",
                         re.M)
SHARED_CODE = "shared"
UNNAMED_NAMESPACE = re.compile(r"\bnamespace\s*\{")
DOCS = ROOT / "docs" / "architecture"
APP_PAGE = "principles.md"  # an app's own, beside its view.vlp
TESTS = SOURCE / "tools"  # the tests and the bench, which alone cite an app's page
LINKED = re.compile(r"\]\(([^)#\s]*principles\.md)\)")
UNCITED = re.compile(r"`[^`\n]*`|<!--.*?-->", re.DOTALL)  # a name in code, the verse
# RC05 and RC08 read the comments of these; the other rules hold for C++ alone.
COMMENTED = ("*.h", "*.cpp", "*.in", "*.glsl", "*.comp", "*.vert", "*.frag")
LONGEST_COMMENT = 15  # lines a comment may run (RC08)
LONGEST_FILE = 1200  # lines a file, or a class's files, run without saying why (CPP12)
# A method defined outside its class, at a line's start, as Schedule::bind( or
# void MenuNode::tabs(: the class it is of.
METHOD = re.compile(r"^[A-Za-z_][^;{}()\n]*?\b([A-Za-z_]\w*)::~?\w+\s*\(", re.MULTILINE)
DEFINED = re.compile(r"\*\*([A-Z]+\d+)\b")
CITED = re.compile(r"\(([^()\n]*)\)")
ID = re.compile(r"\b[A-Z]+\d+[a-z]?\b")  # as V07, or a plan tag as IT1a, which no ID is
WRITES = re.compile(r"\bstd::(?:ofstream|fstream|fopen|filesystem::(?:rename|remove"
                    r"|remove_all|copy|copy_file|create_directory|create_directories"
                    r"|resize_file))\b")
# Each one MSVC failed to take as a name (Compiler Explorer, MSVC 19 latest, /std:c++20
# /W4, 12-16); _event, _super, _interface and the like it takes.
MSVC_KEYWORDS = re.compile(r"\b_(?:alignof|asm|assume|based|cdecl|declspec|except|fastcall"
                           r"|finally|forceinline|inline|int8|int16|int32|int64|leave"
                           r"|multiple_inheritance|ptr32|ptr64|restrict|single_inheritance"
                           r"|sptr|stdcall|try|unaligned|uptr|uuidof|vectorcall"
                           r"|virtual_inheritance|w64)\b")


def blank(match: re.Match) -> str:
    """The literal as spaces, keeping its newlines so line numbers stay true."""
    return re.sub(r"[^\n]", " ", match.group(0))


def ownership(line: str) -> list[str]:
    found = ["std::shared_ptr"] if SHARED.search(line) else []
    if INCLUDE.match(line):  # <new> names a header, which owns nothing
        return found
    for match in NEW_OR_DELETE.finditer(line):
        before = line[:match.start()].rstrip()
        word = match.group(0)
        # operator new and a deleted function (= delete) own nothing.
        if not before.endswith("operator") and not (word == "delete" and before.endswith("=")):
            found.append(f"a naked {word}")
    return found


def long_comments(name: str, text: str) -> list[str]:
    """Each run of more than LONGEST_COMMENT lines that hold only a comment. String
    literals are blanked first, so a // inside one starts no comment."""
    def keep_comments(match: re.Match) -> str:
        return match.group(0) if match.group(0).startswith(("//", "/*")) else blank(match)

    lines = LITERALS.sub(keep_comments, text).splitlines()
    found, run = [], 0
    for number, line in enumerate(lines + [""], 1):
        if line.lstrip().startswith("//"):
            run += 1
            continue
        if run > LONGEST_COMMENT:
            found.append(f"{name}:{number - run}: a comment of {run} lines, past "
                         f"{LONGEST_COMMENT}: keep what the code is for, and say the "
                         "rest where the code does it (RC08)")
        run = 0
    return found


def says_why(text: str) -> bool:
    """Whether the file's first comment, the first run of lines that hold only one,
    names CPP12."""
    first = []
    for line in text.splitlines():
        if line.lstrip().startswith("//"):
            first.append(line)
        elif first:
            break
    return any("CPP12" in line for line in first)


def long_file(name: str, text: str) -> list[str]:
    """A file past LONGEST_FILE lines that does not say why."""
    lines = text.count("\n") + (not text.endswith("\n") and bool(text))
    if lines <= LONGEST_FILE or says_why(text):
        return []
    return [f"{name}: {lines} lines, past {LONGEST_FILE}: split it, or say why at its "
            "top, naming CPP12 in its first comment (CPP12)"]


def split_classes(files: list[Path]) -> list[str]:
    """Each class whose methods several .cpp files of a folder define, past
    LONGEST_FILE lines together, where the header there declaring it does not say why,
    or, with no such header, none of its files does."""
    defined: dict[tuple[Path, str], set[Path]] = {}
    for file in files:
        if file.suffix == ".cpp":
            code = LITERALS.sub(blank, file.read_text(encoding="utf-8"))
            for match in METHOD.finditer(code):
                defined.setdefault((file.parent, match.group(1)), set()).add(file)
    found = []
    for (folder, name), split in sorted(defined.items()):
        if len(split) < 2:
            continue
        texts = {file: file.read_text(encoding="utf-8") for file in split}
        lines = sum(text.count("\n") for text in texts.values())
        if lines <= LONGEST_FILE:
            continue
        declares = re.compile(rf"^\s*(?:class|struct)\s+{re.escape(name)}\b[^;]*$",
                              re.MULTILINE)
        headers = [text for header in sorted(folder.glob("*.h"))
                   if declares.search(text := header.read_text(encoding="utf-8"))]
        if any(says_why(text) for text in (headers or texts.values())):
            continue
        found.append(f"{name_of(folder)}: class {name} is {lines} lines over "
                     f"{len(split)} files ({', '.join(sorted(f.name for f in split))}), past "
                     f"{LONGEST_FILE}: split it, or say why at the top of the header that "
                     "declares it, naming CPP12 and the jobs it holds (CPP12)")
    return found


def citations(name: str, text: str, ids: set[str], apps: set[str]) -> list[str]:
    """ids are what the file may cite; apps the app pages' it may not."""
    found = []
    for comment in LITERALS.finditer(text):
        if not comment.group(0).startswith(("//", "/*")):
            continue
        for cited in CITED.finditer(comment.group(0)):
            line = text.count("\n", 0, comment.start() + cited.start()) + 1
            found += [f"{name}:{line}: {tag} is an app's, which only the tests and the "
                      "bench cite, as the engine and the library rank above every app "
                      "(RC05)"
                      if tag in apps else
                      f"{name}:{line}: {tag} is no principle or requirement, which are all "
                      "a comment cites (RC05)"
                      for tag in ID.findall(cited.group(1)) if tag not in ids]
    return found


def app_pages(folder: Path) -> dict[Path, str]:
    """Each app's own page under the folder, with its text."""
    return {page.resolve(): page.read_text(encoding="utf-8")
            for page in folder.rglob(APP_PAGE)
            if (page.parent / "view.vlp").is_file() and ".vulpen" not in page.parts}


def links(page: Path, pages: dict[Path, str]) -> set[Path]:
    return {target for link in LINKED.findall(pages[page])
            if (target := (page.parent / link).resolve()) in pages}


def above(page: Path, pages: dict[Path, str]) -> set[Path]:
    """The app pages this one ranks below: those it links to, and theirs."""
    found, todo = set(), [page]
    while todo:
        for target in links(todo.pop(), pages) - found:
            found.add(target)
            todo.append(target)
    return found


def app_rules(ids: set[str], pages: dict[Path, str]) -> list[str]:
    found = []
    for page, text in pages.items():
        name, own = name_of(page), set(DEFINED.findall(text))
        ranks_below = above(page, pages)
        if page in ranks_below:
            found.append(f"{name}: links round to itself, so it ranks below none of the "
                         "pages it builds on (RC05)")
        found += [f"{name}: {tag} is the principles' or the requirements' too (RC05)"
                  for tag in sorted(own & ids)]
        cites = ids | own | {tag for other in ranks_below
                             for tag in DEFINED.findall(pages[other])}
        found += [f"{name}: {tag} is defined on no page it ranks below: it cites only "
                  "principles.md, requirements.md and the app pages it links to (RC05)"
                  for tag in sorted(set(ID.findall(UNCITED.sub("", text))) - cites)]
    return found


def name_of(file: Path) -> str:
    """From the repository's top, as git names it and a terminal finds it, and one outside
    the tree, as a project run.sh mounts, whole."""
    if ROOT in file.parents:
        return file.relative_to(ROOT).as_posix()
    return file.as_posix()


def problems(file: Path) -> list[str]:
    name = name_of(file)
    code = LITERALS.sub(blank, file.read_text(encoding="utf-8"))
    found = []
    for number, line in enumerate(code.splitlines(), 1):
        found += [f"{name}:{number}: {what} (RC03)" for what in ownership(line)]
        found += [f"{name}:{number}: {word} is a keyword to MSVC, so Windows fails to build "
                  "it: name it otherwise (RP01)" for word in MSVC_KEYWORDS.findall(line)]
    if file.parent.name == CONTRACTS and file.suffix == ".h" and not VIEW_NAMESPACE.search(code):
        found.append(f"{name}: a C++ contract opens namespace VP_VIEW, so two views' copies "
                     "of it stay two types (RV05)")
    for body in BOTH_BODY.finditer(code):
        found += [f"{name}:{code.count(chr(10), 0, body.start(1) + held.start()) + 1}: a "
                  "contract both languages include holds a bool, which C++ writes as one "
                  "byte and a shader reads as four: a uint holds it in both (RA03)"
                  for held in BOOL.finditer(body.group(1))]
        found += [f"{name}:{code.count(chr(10), 0, body.start(1) + held.start()) + 1}: a "
                  "contract both languages include is one text for both: a conditional "
                  "between VP_BOTH_BEGIN and VP_BOTH_END gives each its own, which the "
                  "loader's check of the name and the size cannot tell apart (RA03, C02)"
                  for held in CONDITIONAL.finditer(body.group(1))]
    if file.parent.name == SHARED_CODE and not UNNAMED_NAMESPACE.search(code):
        found.append(f"{name}: shared code opens the unnamed namespace, so each part holds its "
                     "own copy (RV09)")
    if name not in PLATFORM:
        for match in INCLUDE.finditer(code):
            header = match.group(1)
            if ("." in header or "/" in header) and not header.startswith(LIBRARIES):
                line = code.count("\n", 0, match.start()) + 1
                found.append(f"{name}:{line}: <{header}> outside the platform files (RA01)")
        for match in OS_TESTS.finditer(code):
            line = code.count("\n", 0, match.start()) + 1
            found.append(f"{name}:{line}: {match.group(0)} outside the platform files (RA01)")
        for match in WRITES.finditer(code):
            line = code.count("\n", 0, match.start()) + 1
            found.append(f"{name}:{line}: {match.group(0)} writes outside the platform "
                         "files; save through Files::save (RA04)")
        if name.startswith(ENGINE) and not name.startswith(RECIPES):
            for match in UNREPLAYED.finditer(code):
                line = code.count("\n", 0, match.start()) + 1
                found.append(f"{name}:{line}: {match.group(0)} outside the platform files: "
                             "time and chance are inputs, and the time is Clocks' to give "
                             "(C01)")
    return found


def twice_declared(files: list[Path]) -> list[str]:
    """A struct two one-file contracts of one folder declare. The loader holds such a
    contract to its shader by the struct's name and size alone, so C++ including one file
    and the shader the other pass as one where their members only change places."""
    declared: dict[tuple[Path, str], list[Path]] = {}
    for file in files:
        if file.parent.name == CONTRACTS and file.suffix == ".h":
            code = LITERALS.sub(blank, file.read_text(encoding="utf-8"))
            for body in BOTH_BODY.finditer(code):
                for struct in STRUCT.findall(body.group(1)):
                    declared.setdefault((file.parent, struct), []).append(file)
    return [f"{name_of(where[1])}: struct {struct} is declared in {name_of(where[0])} too: "
            "a contract both languages include is held to its shader by its struct's name "
            "and size alone, so one name is one file's (RA03, C02)"
            for (_, struct), where in sorted(declared.items()) if len(where) > 1]


def main() -> None:
    ids = set(DEFINED.findall("".join((DOCS / rules).read_text(encoding="utf-8")
                                      for rules in ("principles.md", "requirements.md"))))
    folder = (Path(sys.argv[sys.argv.index("--view") + 1]).resolve() if "--view" in sys.argv
              else SOURCE)
    files = sorted(file for suffix in COMMENTED for file in folder.rglob(suffix)
                   if file.is_file() and VENDORED not in file.parents
                   and ".vulpen" not in file.parts)
    pages = app_pages(folder)
    apps = {tag for text in pages.values() for tag in DEFINED.findall(text)}
    found = app_rules(ids, pages)
    for file in files:
        text = file.read_text(encoding="utf-8")
        tests = TESTS in file.parents
        found += citations(name_of(file), text, ids | apps if tests else ids,
                           set() if tests else apps)
        found += long_comments(name_of(file), text)
        found += long_file(name_of(file), text)
        if file.suffix in (".h", ".cpp"):
            found += problems(file)
    found += split_classes(files)
    found += twice_declared(files)
    if found:
        sys.exit("\n".join(found))


if __name__ == "__main__":
    main()
