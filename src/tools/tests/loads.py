#!/usr/bin/env python3
"""Fail when a node loads a module a live build rewrote before the build swaps it in
(V11, A03).

Two nodes share only the contract on their connection (V11). A live build rewrites a
view's modules one by one, and swaps them in together once it ends. A node that loaded
its module from the build tree midway would run code from the new contract beside code
from the old one, so a call lands in the wrong method with no error at all, or the module
is read while the linker still writes it.

The test hosts a view whose contract declares first() and second(); node w answers 1 and
2, node slow takes seconds to compile, so a build stays open. Once hosted, the contract
swaps the two, which rebuilds every module; as soon as the build has rewritten the module
of a node r not added yet, r is added, reading w through the contract. r must say first()
answers 1: it waits for the build's end, then runs the new code beside new code.

Then the contract swaps them back while slow fails late, after a node q not added yet was
rebuilt: the failed build swaps nothing in, so w keeps the code from before. q, added
then, must wait till slow is mended and a build swaps all in, and say 1.

Usage: python3 src/tools/tests/loads.py VULPEN
"""
import os
import sys
import tempfile
import time
from pathlib import Path

from harness import ROOT, unmount
from soak import SWAP_TIMEOUT, Run  # a run whose lines are read as they come

CLI = ROOT / "src" / "runtime" / "recipes" / "vulpen" / "cli" / "view.vlp"
MODULE = "module.dll" if os.name == "nt" else "module.so"  # a node's, as the build names it
SAID_TIMEOUT = 120  # seconds for the build to end and r to speak
REWRITE_TIMEOUT = 120  # seconds for the build to rewrite r's module
POLL_S = 0.02

CONTRACT = """#pragma once

#include <vector>

namespace VP_VIEW {{

struct Speaker {{
  virtual ~Speaker() = default;
{methods}}};

struct Speakers {{
  std::vector<const Speaker *> all;
}};

}} // namespace VP_VIEW
"""
FIRST = "  virtual int first() const = 0;\n"
SECOND = "  virtual int second() const = 0;\n"

NODES = {
    "w": """#include "contracts/Speaker.h"
#include "runtime/Operator.h"

namespace {

class W final : public VP::Operator, public VP_VIEW::Speaker {
  int first() const override { return 1; }
  int second() const override { return 2; }
  void bind(VP::Bind &node) override {
    node.output<VP_VIEW::Speakers>("speakers").all = {this};
  }
  void cook(VP::Cook &) override {}
};

} // namespace

VP_OPERATOR(W);
""",
    "r": """#include "contracts/Speaker.h"
#include "runtime/Operator.h"

#include <format>

namespace {

class R final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _speakers = &node.input<VP_VIEW::Speakers>("speakers");
  }
  void cook(VP::Cook &frame) override {
    for (const VP_VIEW::Speaker *speaker : _speakers->all)
      frame.log(VP::Level::warn, std::format("first says {}", speaker->first()));
  }
  const VP_VIEW::Speakers *_speakers = nullptr;
};

} // namespace

VP_OPERATOR(R);
""",
    # Seconds of constant evaluation, so the build is still open once r's module is new.
    # Each spin is a constant of its own, as the compiler counts each constant's steps
    # against a limit, which the sanitizers' checks in the asan build reach sooner.
    "slow": """#include "contracts/Speaker.h"
#include "runtime/Operator.h"

namespace {

template <int K> constexpr unsigned long long spin() {
  unsigned long long sum = K;
  for (unsigned long long at = 0; at < 200000; ++at)
    sum += at * at % 7;
  return sum;
}
template <int K> constexpr unsigned long long spun = spin<K>();
template <int... K> constexpr unsigned long long all() { return (spun<K> + ...); }
constexpr unsigned long long a = all<0, 1, 2, 3, 4, 5, 6, 7>();
constexpr unsigned long long b = all<8, 9, 10, 11, 12, 13, 14, 15>();

class Slow final : public VP::Operator {
  void bind(VP::Bind &) override {}
  void cook(VP::Cook &) override { _sum = a + b; }
  unsigned long long _sum = 0;
};

} // namespace

VP_OPERATOR(Slow);
""",
}

NODES["q"] = NODES["r"].replace("class R ", "class Q ").replace("VP_OPERATOR(R)",
                                                                 "VP_OPERATOR(Q)")
# Fails once its seconds of evaluation are done, so the build rewrote the others first.
BREAK = "static_assert(a + b == 0, \"slow fails late\");\n} // namespace\n"

# r and q have folders but no section yet: the build makes their modules, and no node
# loads them.
MANIFEST = '[manifest]\nversion = 1\n\n[node "w"]\n\n[node "slow"]\n'


def written(path: Path) -> int | None:
    try:
        return path.stat().st_mtime_ns
    except FileNotFoundError:
        return None


def added_once_rewritten(one: Run, module: Path, before: int, node: str) -> None:
    """Adds the node, reading w, as soon as the build has rewritten its module."""
    end = time.monotonic() + REWRITE_TIMEOUT
    while written(module) == before:
        if time.monotonic() > end:
            sys.exit(f"the build did not rewrite {module}")
        time.sleep(POLL_S)
    one.type(f"node add {node}")
    one.type(f"connect speakers w.speakers {node}.speakers")


def main() -> None:
    vulpen = sys.argv[1]
    with tempfile.TemporaryDirectory() as temporary:
        view = Path(temporary) / f"loads-{os.getpid()}"
        try:
            (view / "contracts").mkdir(parents=True)
            contract = view / "contracts" / "Speaker.h"
            contract.write_text(CONTRACT.format(methods=FIRST + SECOND), encoding="utf-8")
            for name, code in NODES.items():
                (view / name).mkdir()
                code_file = view / name / f"{name.capitalize()}.cpp"
                code_file.write_text(code, encoding="utf-8")
            (view / "view.vlp").write_text(MANIFEST, encoding="utf-8")
            one = Run(vulpen, [CLI, "--fps", 60, "--log", "info"], headless=True,
                      listen=True, typed=True)
            one.type(f"view load {view}")
            if "{!!!}" in (line := one.wait_for("and swapped", SWAP_TIMEOUT)):
                sys.exit(f"hosting the view was refused: {line.strip()}")
            built = Path(vulpen).resolve().parent / "views" / view.name
            modules = {node: built / node / MODULE for node in ("r", "q")}
            before = {node: written(file) for node, file in modules.items()}
            if None in before.values():
                sys.exit(f"the build made no module for r or q in {built}")
            contract.write_text(CONTRACT.format(methods=SECOND + FIRST), encoding="utf-8")
            added_once_rewritten(one, modules["r"], before["r"], "r")
            said = one.wait_for("r: first says", SAID_TIMEOUT)
            if "first says 1" not in said:
                sys.exit(f"r ran beside code from another build: {said.strip()}")
            # Slow fails, so nothing swaps in and w keeps the code from before.
            slow = view / "slow" / "Slow.cpp"
            mended = slow.read_text(encoding="utf-8")
            q_from = written(modules["q"])
            broken = mended.replace("} // namespace\n", BREAK, 1)
            slow.write_text(broken, encoding="utf-8")
            contract.write_text(CONTRACT.format(methods=FIRST + SECOND), encoding="utf-8")
            failed = one.wait_for("live: the build of", SWAP_TIMEOUT)
            if "live: the build of" not in failed or written(modules["q"]) == q_from:
                sys.exit(f"the build did not fail after rewriting q: {failed.strip()}")
            one.type("node add q")
            one.type("disconnect speakers")
            one.type("connect speakers w.speakers r.speakers q.speakers")
            # Mended, the next build swaps every module in together.
            slow.write_text(mended, encoding="utf-8")
            line = one.wait_for("q: first says", SAID_TIMEOUT)
            one.stop()
        finally:
            unmount(vulpen, view)
    if "first says 1" not in line:
        sys.exit(f"q ran beside code from before a failed build: {line.strip()}")
    print(f"r: {said.strip()}\nq: {line.strip()}")


if __name__ == "__main__":
    main()
