#pragma once

#include "runtime/Operator.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "The voice of one crying in the wilderness, Prepare ye the way of the Lord, make his
// paths straight." Mark 1:3

// What a folder holds, as the file port lists it; nothing for one it cannot list, as a
// folder its owner keeps closed to others, which a part looking through folders passes
// as it passes a file it cannot read.
inline std::vector<std::string> names_in(VP::FilePort &files, const std::string &folder) {
  try {
    return files.list(folder);
  } catch (const std::runtime_error &) {
    return {};
  }
}

// The names in each folder looked in, each folder listed once, kept by the part that
// looks, as the relations part keeps them between the frames a reading takes, so where a
// file's names lead is found alike by every part that follows them (RV09).
class Listed {
public:
  Listed(VP::FilePort &files, std::map<std::string, std::vector<std::string>> &names)
      : _files(files), _names(names) {}

  // What a folder holds, as names_in gives it.
  const std::vector<std::string> &names(const std::string &folder) {
    auto found = _names.find(folder);
    if (found == _names.end())
      found = _names.emplace(folder, names_in(_files, folder)).first;
    return found->second;
  }

  // Whether a file or a folder is there.
  bool there(const std::filesystem::path &path) {
    const std::vector<std::string> &held = names(path.parent_path().string());
    const std::string name = path.filename().string();
    return std::ranges::find(held, name) != held.end() ||
           std::ranges::find(held, name + '/') != held.end();
  }

private:
  VP::FilePort &_files;
  std::map<std::string, std::vector<std::string>> &_names;
};

// Where a name a file says leads: from the file's folder, or, where it climbs, from a
// folder holding it, as a compiler's include path and CMake's source folder reach; empty
// for nowhere.
inline std::string resolved(Listed &listed,
                            const std::filesystem::path &folder,
                            std::string_view name,
                            bool climbs) {
  while (name.ends_with('/'))
    name.remove_suffix(1);
  if (name.empty())
    return {};
  for (std::filesystem::path from = folder;; from = from.parent_path()) {
    std::filesystem::path path = (from / std::string(name)).lexically_normal();
    if (!path.has_filename()) // a/b/.. is a/, the folder a
      path = path.parent_path();
    if (listed.there(path))
      return path.generic_string();
    if (!climbs || from == from.parent_path())
      return {};
  }
}

// A recipe a manifest's node uses, by its name, in the library's parts or components,
// from a folder holding the manifest; a drop's copy, named with an @, is the view's own,
// and no name, as a recipe = row a person is typing, names none.
inline std::string
recipe(Listed &listed, const std::filesystem::path &folder, std::string_view name) {
  if (name.empty() || name.find('@') != std::string_view::npos)
    return {};
  for (const std::string_view kind :
       {"parts/", "components/", "library/parts/", "library/components/"})
    if (std::string found =
            resolved(listed, folder, std::string(kind) + std::string(name), true);
        !found.empty())
      return found;
  return {};
}

// A run of letters whose capitals fold to small letters a fixed step on: each letter in
// first..last, or, in pairs, every other one from first, each capital before its small
// letter, as Unicode's case folding has them and NTFS and APFS fold names (F-360).
struct CaseRun {
  char32_t first;
  char32_t last;
  char32_t step;
  bool pairs;
};

// The alphabets names in Europe, the Americas, Vietnam and Armenia are written in, and
// fullwidth Latin; Georgian, Cherokee and the rarer scripts stay apart, as do the
// Turkish dotted and dotless i, which fold apart there too.
inline constexpr std::array<CaseRun, 26> case_runs{{
    {0x41, 0x5A, 0x20, false},     // A-Z
    {0xC0, 0xD6, 0x20, false},     // Latin-1
    {0xD8, 0xDE, 0x20, false},     // past the multiplication sign
    {0x100, 0x12F, 1, true},       // Latin Extended-A
    {0x132, 0x137, 1, true},       //
    {0x139, 0x148, 1, true},       //
    {0x14A, 0x177, 1, true},       //
    {0x179, 0x17E, 1, true},       //
    {0x1CD, 0x1DC, 1, true},       // Latin Extended-B
    {0x1DE, 0x1EF, 1, true},       //
    {0x1F8, 0x21F, 1, true},       // Romanian's comma below too
    {0x222, 0x233, 1, true},       //
    {0x388, 0x38A, 0x25, false},   // Greek with an accent
    {0x38E, 0x38F, 0x3F, false},   //
    {0x391, 0x3A1, 0x20, false},   // Greek
    {0x3A3, 0x3AB, 0x20, false},   //
    {0x400, 0x40F, 0x50, false},   // Cyrillic
    {0x410, 0x42F, 0x20, false},   //
    {0x460, 0x481, 1, true},       //
    {0x48A, 0x4BF, 1, true},       // Ukrainian's and Kazakh's own
    {0x4C1, 0x4CE, 1, true},       //
    {0x4D0, 0x52F, 1, true},       //
    {0x531, 0x556, 0x30, false},   // Armenian
    {0x1E00, 0x1E95, 1, true},     // Latin Extended Additional
    {0x1EA0, 0x1EFF, 1, true},     // Vietnamese
    {0xFF21, 0xFF3A, 0x20, false}, // fullwidth Latin
}};

// Letters that fold alone, and three that fold to another's small letter: a word's last
// sigma to sigma, the micro sign to mu, the long s to s.
inline constexpr std::array<std::pair<char32_t, char32_t>, 7> case_points{{
    {0x178, 0xFF},
    {0x386, 0x3AC},
    {0x38C, 0x3CC},
    {0x4C0, 0x4CF},
    {0x3C2, 0x3C3},
    {0xB5, 0x3BC},
    {0x17F, U's'},
}};

// A letter of a name in its small case, as those fold it; any other is itself.
inline char32_t folded(char32_t letter) {
  for (const CaseRun &run : case_runs)
    if (letter >= run.first && letter <= run.last &&
        (!run.pairs || (letter - run.first) % 2 == 0))
      return letter + run.step;
  for (const auto &[capital, small] : case_points)
    if (letter == capital)
      return small;
  return letter;
}

// Past every letter: a byte that starts none UTF-8 encodes, as a continuation byte, a
// letter cut short, written longer than it needs or past U+10FFFF, reads as this past
// its own value, so it is one only with the same byte, never with a letter.
constexpr char32_t not_a_letter = 0x110000;

// The letter UTF-8 holds at at, past which at moves.
inline char32_t letter_at(std::string_view name, std::size_t &at) {
  constexpr std::array<char32_t, 4> least{0, 0x80, 0x800, 0x10000}; // by bytes past one
  const auto lead = static_cast<unsigned char>(name[at++]);
  if (lead < least[1])
    return lead;
  const std::size_t more = lead >= 0xF8   ? 0
                           : lead >= 0xF0 ? 3
                           : lead >= 0xE0 ? 2
                           : lead >= 0xC0 ? 1
                                          : 0;
  if (more == 0 || at + more > name.size())
    return not_a_letter + lead;
  char32_t letter = lead & (0x3F >> more);
  for (std::size_t next = 0; next < more; ++next) {
    const auto byte = static_cast<unsigned char>(name[at + next]);
    if ((byte & 0xC0) != 0x80)
      return not_a_letter + lead;
    letter = (letter << 6) | (byte & 0x3F);
  }
  if (letter < least[more] || letter >= not_a_letter)
    return not_a_letter + lead;
  at += more;
  return letter;
}

// Whether two names are one on Windows' and macOS' file systems, which read a name's
// letters alike but for case: so a part asking whether a name is taken refuses one a
// checkout there could not hold beside the other, on every system (F-234), Über beside
// über too (F-360). macOS also reads a letter written whole or as its base and accent as
// one, which this does not tell.
inline bool same_name(std::string_view one, std::string_view other) {
  std::size_t at_one = 0;
  std::size_t at_other = 0;
  while (at_one < one.size() && at_other < other.size())
    if (folded(letter_at(one, at_one)) != folded(letter_at(other, at_other)))
      return false;
  return at_one == one.size() && at_other == other.size();
}

// The name a folder lists, as listed, a folder's with its / after it, that is one with
// the name, by same_name; none where it lists none such.
inline std::optional<std::string> listed_as(const std::vector<std::string> &names,
                                            std::string_view name) {
  for (const std::string &listed : names)
    if (same_name(std::string_view(listed).substr(
                      0, listed.size() - (listed.ends_with('/') ? 1 : 0)),
                  name))
      return listed;
  return std::nullopt;
}

} // namespace
