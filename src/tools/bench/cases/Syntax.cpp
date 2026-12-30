#include "shared/Syntax.h"

#include "tools/bench/Bench.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

// The library's shared/Syntax.h: which role each run of a file's row takes. A row of a
// check is a row of a file and its runs after it, each a role and how many bytes it
// takes. The words of the languages show in the editor's pictures; what is held here is a
// diff, whose rows are told apart by where they stand.

namespace VP::bench {

namespace {

constexpr std::array<std::string_view, 21> diff{"diff --git a/a.md b/a.md",
                                                "index 1f2..3d4 100644",
                                                "--- a/a.md",
                                                "+++ b/a.md",
                                                "@@ -1,3 +1,4 @@ a heading",
                                                " kept",
                                                "--- a rule, removed",
                                                "+++ a rule, added",
                                                "+// no comment",
                                                "",
                                                " kept after a row trimmed",
                                                "\\ No newline at end of file",
                                                "+last",
                                                "@@ -9 +9 @@",
                                                "-gone",
                                                "diff --git a/b.md b/b.md",
                                                "--- a/b.md",
                                                "+++ /dev/null",
                                                "@@ -1 +0,0 @@",
                                                "-gone",
                                                "-- "};

} // namespace

void cases(Bench &bench) {
  bench.check("Syntax.h/syntax_of", [](Rows &rows) {
    for (const std::string_view path : {"a.cpp",
                                        "a.frag",
                                        "view.vlp",
                                        "a.py",
                                        "CMakeLists.txt",
                                        "run.sh",
                                        "2.diff",
                                        "a.patch",
                                        "diff",
                                        "a.md",
                                        ""})
      rows.row(std::format("\"{}\" -> {}", path, static_cast<int>(::syntax_of(path))));
  });
  bench.check("Syntax.h/scan", [](Rows &rows) {
    ::Open open = ::Open::none;
    for (std::size_t at = 0; at < diff.size(); ++at) {
      std::string runs;
      open = ::scan(diff[at],
                    ::Syntax::diff,
                    open,
                    [&](std::size_t from, std::size_t to, std::uint32_t role) {
                      runs += std::format(" {} {}", VP_VIEW::role_names[role], to - from);
                    });
      rows.row(std::format("diff {:02}: \"{}\" ->{}", at + 1, diff[at], runs));
    }
  });
}

} // namespace VP::bench
