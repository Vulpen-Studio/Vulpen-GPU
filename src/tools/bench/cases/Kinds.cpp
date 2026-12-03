#include "shared/Kinds.h"

#include "tools/bench/Bench.h"

#include <format>
#include <string_view>

// The library's shared/Kinds.h: the theme's role a file shows in, by its name, as the
// graph's boxes and the file tree's rows show it, so a name read wrong colors a file as
// another kind in both.

namespace VP::bench {

void cases(Bench &bench) {
  bench.sweep("Kinds.h/file_role", file_role);
  // Each ending the table holds, a whole name, hidden names, an ending in another case,
  // one ending only inside the name, and none.
  bench.check("Kinds.h/file_role", [](Rows &rows) {
    for (const std::string_view name :
         {"README.md",      "tool.py", "Run.cpp",  "Run.h",    "Run.hpp", "x.cmake",
          "CMakeLists.txt", "A.glsl",  "A.vert",   "A.frag",   "A.comp",  "A.tesc",
          "A.tese",         "A.geom",  "view.vlp", "run.sh",   "run.ps1", "theme.ini",
          ".gitignore",     ".h",      "Run.CPP",  "a.md.txt", "LICENSE", ""})
      rows.row(
          std::format("{} -> {}", escaped(name), VP_VIEW::role_names[file_role(name)]));
  });
}

} // namespace VP::bench
