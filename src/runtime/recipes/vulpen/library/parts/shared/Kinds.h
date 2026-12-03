#pragma once

#include "contracts/Palette.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

namespace {

// "I am the good shepherd, and know my sheep, and am known of mine." John 10:14

// The role of a file by its name, as the theme names one for each language the
// repository is written in (RC00), its docs, its manifests and its settings: hidden for a
// name starting with a dot, else by its ending, or its whole name; file for any other. So
// the graph's boxes and the file tree's rows show a file in one color (RV09).
constexpr std::array<std::pair<std::string_view, std::uint32_t>, 18> file_roles{
    {{".md", VP_VIEW::role("markdown")},
     {".py", VP_VIEW::role("python")},
     {".cpp", VP_VIEW::role("cpp")},
     {".h", VP_VIEW::role("header")},
     {".hpp", VP_VIEW::role("header")},
     {".cmake", VP_VIEW::role("cmake")},
     {"CMakeLists.txt", VP_VIEW::role("cmake")},
     {".glsl", VP_VIEW::role("glsl")},
     {".vert", VP_VIEW::role("vert")},
     {".frag", VP_VIEW::role("frag")},
     {".comp", VP_VIEW::role("comp")},
     {".tesc", VP_VIEW::role("tesc")},
     {".tese", VP_VIEW::role("tese")},
     {".geom", VP_VIEW::role("geom")},
     {".vlp", VP_VIEW::role("manifest")},
     {".sh", VP_VIEW::role("shell")},
     {".ps1", VP_VIEW::role("shell")},
     {".ini", VP_VIEW::role("ini")}}};

inline std::uint32_t file_role(std::string_view name) {
  if (name.starts_with('.'))
    return VP_VIEW::role("hidden");
  const auto found = std::ranges::find_if(
      file_roles, [&](const auto &ending) { return name.ends_with(ending.first); });
  return found == file_roles.end() ? VP_VIEW::role("file") : found->second;
}

} // namespace
