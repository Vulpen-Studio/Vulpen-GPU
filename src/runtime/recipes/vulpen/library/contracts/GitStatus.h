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

// A file open in an editor as its repository's last commit holds it: its path, as the
// editor names it, git's name of what the commit holds, which tells one text from another
// in a few bytes, and that text. A file git would take and holds none of yet, as a new
// one, is named new, its text empty.
struct Committed {
  std::string path;
  std::string blob;
  std::string text;
};

// What the git-status part hands on: each file and folder a remote lacks, in the
// repositories holding the views vulpen hosts, by absolute path, its folders joined by /,
// sorted; the readings that changed it so far, so a part shows it anew only then; and the
// files open in the editors it hands this to, those of a repository alone.
struct GitStatus {
  std::vector<std::pair<std::string, GitMark>> marked;
  std::uint64_t changes = 0;
  std::vector<Committed> committed;

  GitMark of(std::string_view path) const {
    const auto found = std::ranges::lower_bound(
        marked, path, {}, [](const auto &mark) { return std::string_view(mark.first); });
    return found != marked.end() && found->first == path ? found->second : GitMark::none;
  }

  // An open file as the last commit holds it; null for one git holds not and would not
  // take, or that no reading told of yet.
  const Committed *commit_of(std::string_view path) const {
    const auto found = std::ranges::find(committed, path, &Committed::path);
    return found == committed.end() ? nullptr : &*found;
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
