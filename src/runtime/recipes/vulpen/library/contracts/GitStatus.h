#pragma once

#include "contracts/Palette.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace VP_VIEW {

// "Neither is there any creature that is not manifest in his sight: but all things are
// naked and opened unto the eyes of him with whom we have to do." Hebrews 4:13

// What git says of a file or a folder that a remote lacks: changed, as edited, staged or
// committed since a remote took it, or untracked, as git holds it not at all. A folder
// holding either says so too, changed over untracked.
enum class GitMark : std::uint8_t { none, untracked, changed };

// What the git-status part hands on: each file and folder a remote lacks, in the
// repositories holding the views vulpen hosts, by absolute path, its folders joined by /,
// sorted; and the readings that changed it so far, so a part shows it anew only then.
struct GitStatus {
  std::vector<std::pair<std::string, GitMark>> marked;
  std::uint64_t changes = 0;

  GitMark of(std::string_view path) const {
    const auto found = std::ranges::lower_bound(
        marked, path, {}, [](const auto &mark) { return std::string_view(mark.first); });
    return found != marked.end() && found->first == path ? found->second : GitMark::none;
  }
};

// How a part shows a mark other than none, alike in each, as VS Code shows them: the name
// in the warning's amber with an M while changed, in the string's green with a U while
// untracked.
inline std::uint32_t git_role(GitMark mark) {
  return mark == GitMark::changed ? role("warning") : role("string");
}

inline char git_letter(GitMark mark) {
  return mark == GitMark::changed ? 'M' : 'U';
}

} // namespace VP_VIEW
