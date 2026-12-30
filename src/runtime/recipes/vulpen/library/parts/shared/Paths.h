#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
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

// A path as the folder holding it lists it: no . or .. in it, and no / at its end.
inline std::filesystem::path as_listed(std::filesystem::path path) {
  path = path.lexically_normal();
  return path.filename().empty() ? path.parent_path() : path;
}

// Whether a file is there, by what its folder lists, as an empty one reads the same as
// none.
inline bool listed_file(VP::FilePort &files, const std::filesystem::path &path) {
  const std::vector<std::string> names = files.list(path.parent_path().string());
  return std::ranges::find(names, path.filename().string()) != names.end();
}

// Whether a folder is there, which its own folder lists with a / after its name. A root,
// as / or C:\, which no folder lists, is there while it lists anything.
inline bool listed_folder(VP::FilePort &files, const std::filesystem::path &given) {
  const std::filesystem::path path = as_listed(given);
  const std::vector<std::string> names = files.list(path.parent_path().string());
  return path == path.parent_path()
             ? !names.empty()
             : std::ranges::find(names, path.filename().string() + '/') != names.end();
}

// Whether a file or a folder is there.
inline bool listed_path(VP::FilePort &files, const std::filesystem::path &path) {
  return listed_file(files, as_listed(path)) || listed_folder(files, path);
}

// A path as cd answers it, from where vulpen started, as a prompt names a folder.
inline std::string said_path(const std::filesystem::path &path) {
  return VP::named_from(path, std::filesystem::current_path()).generic_string();
}

// A folder cd goes to, whole and normal, by its path, refused where none is there, naming
// why, so a line refused moves nothing; one for the graph and a terminal alike. A root,
// as / or C:\, which no folder lists, is one while it lists anything.
inline void must_be_folder(VP::FilePort &files, const std::filesystem::path &path) {
  if (!listed_folder(files, path))
    throw std::runtime_error(std::format("{} is no folder", said_path(path)));
}

// Deletes a folder and all it holds, by the file port, which the last file of a folder
// may take with it. A link, a folder's too, goes as the link, so nothing it leads to,
// outside the folder, is ever deleted through it (F-235).
inline void remove_all(VP::FilePort &files, const std::filesystem::path &folder) {
  if (files.linked(folder.string()))
    return files.remove(folder.string());
  for (const std::string &name : files.list(folder.string()))
    if (name.ends_with('/'))
      remove_all(files, folder / std::string_view(name).substr(0, name.size() - 1));
    else
      files.remove((folder / name).string());
  if (listed_path(files, folder))
    files.remove(folder.string());
}

// The top of the repository a folder is in: the nearest folder, from it up, that holds
// .git, a folder or, as a worktree's, a file; none outside one. One rule for the parts
// that stop there, as the graph going up and a tree showing a project's files (RV09).
inline std::optional<std::filesystem::path> repository_top(VP::FilePort &files,
                                                           std::filesystem::path folder) {
  for (;; folder = folder.parent_path()) {
    const std::vector<std::string> names = names_in(files, folder.string());
    if (std::ranges::find(names, ".git/") != names.end() ||
        std::ranges::find(names, ".git") != names.end())
      return folder;
    if (folder == folder.parent_path())
      return std::nullopt;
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

// A recipe a manifest's node uses, by its name, in a folder the library holds recipes in,
// from a folder holding the manifest, and only a folder holding the recipe's own, as the
// engine finds it; a drop's copy, named with an @, is the view's own, and no name, as a
// recipe = row a person is typing, names none.
inline std::string
recipe(Listed &listed, const std::filesystem::path &folder, std::string_view name) {
  if (name.empty() || name.find('@') != std::string_view::npos)
    return {};
  for (const std::string_view library : {"", "library/"})
    for (const std::string_view kind : {"parts", "components", "ide", "postfx"})
      if (std::string found =
              resolved(listed, folder, std::format("{}{}/{}", library, kind, name), true);
          !found.empty() && listed.there(std::filesystem::path(found) / "view.vlp"))
        return found;
  return {};
}

// A run of letters whose capitals fold a fixed step on, mostly to their small letters:
// each letter in first..last, or, in pairs, every other one from first.
struct CaseRun {
  char32_t first;
  char32_t last;
  int step;
  bool pairs;
};

// Every letter Unicode 15.0.0's simple case folding (CaseFolding.txt, its C and S
// rows) folds to another in the blocks of Latin, Greek, Cyrillic, Armenian, Latin
// Extended Additional and fullwidth Latin, 629 letters, as NTFS and APFS fold names
// (F-360), written out from Python's str.casefold over those blocks, each run as long
// as it goes, and the one S row there, capital sharp s to ß, which casefold's full
// folding writes as ss. Latin Extended-C and -D, Greek Extended, Cyrillic Extended-B,
// Georgian, Cherokee and the scripts past them stay apart, as do the Turkish dotted i
// and ß itself, which fold to two letters.
inline constexpr std::array<CaseRun, 101> case_runs{{
    // Latin, Latin-1 and Latin Extended-A and -B
    {0x41, 0x5A, 0x20, false},
    {0xB5, 0xB5, 0x307, false},
    {0xC0, 0xD6, 0x20, false},
    {0xD8, 0xDE, 0x20, false},
    {0x100, 0x12E, 0x1, true},
    {0x132, 0x136, 0x1, true},
    {0x139, 0x147, 0x1, true},
    {0x14A, 0x176, 0x1, true},
    {0x178, 0x178, -0x79, false},
    {0x179, 0x17D, 0x1, true},
    {0x17F, 0x17F, -0x10C, false},
    {0x181, 0x181, 0xD2, false},
    {0x182, 0x184, 0x1, true},
    {0x186, 0x186, 0xCE, false},
    {0x187, 0x187, 0x1, false},
    {0x189, 0x18A, 0xCD, false},
    {0x18B, 0x18B, 0x1, false},
    {0x18E, 0x18E, 0x4F, false},
    {0x18F, 0x18F, 0xCA, false},
    {0x190, 0x190, 0xCB, false},
    {0x191, 0x191, 0x1, false},
    {0x193, 0x193, 0xCD, false},
    {0x194, 0x194, 0xCF, false},
    {0x196, 0x196, 0xD3, false},
    {0x197, 0x197, 0xD1, false},
    {0x198, 0x198, 0x1, false},
    {0x19C, 0x19C, 0xD3, false},
    {0x19D, 0x19D, 0xD5, false},
    {0x19F, 0x19F, 0xD6, false},
    {0x1A0, 0x1A4, 0x1, true},
    {0x1A6, 0x1A6, 0xDA, false},
    {0x1A7, 0x1A7, 0x1, false},
    {0x1A9, 0x1A9, 0xDA, false},
    {0x1AC, 0x1AC, 0x1, false},
    {0x1AE, 0x1AE, 0xDA, false},
    {0x1AF, 0x1AF, 0x1, false},
    {0x1B1, 0x1B2, 0xD9, false},
    {0x1B3, 0x1B5, 0x1, true},
    {0x1B7, 0x1B7, 0xDB, false},
    {0x1B8, 0x1B8, 0x1, false},
    {0x1BC, 0x1BC, 0x1, false},
    {0x1C4, 0x1C4, 0x2, false},
    {0x1C5, 0x1C5, 0x1, false},
    {0x1C7, 0x1C7, 0x2, false},
    {0x1C8, 0x1C8, 0x1, false},
    {0x1CA, 0x1CA, 0x2, false},
    {0x1CB, 0x1DB, 0x1, true},
    {0x1DE, 0x1EE, 0x1, true},
    {0x1F1, 0x1F1, 0x2, false},
    {0x1F2, 0x1F4, 0x1, true},
    {0x1F6, 0x1F6, -0x61, false},
    {0x1F7, 0x1F7, -0x38, false},
    {0x1F8, 0x21E, 0x1, true},
    {0x220, 0x220, -0x82, false},
    {0x222, 0x232, 0x1, true},
    {0x23A, 0x23A, 0x2A2B, false},
    {0x23B, 0x23B, 0x1, false},
    {0x23D, 0x23D, -0xA3, false},
    {0x23E, 0x23E, 0x2A28, false},
    {0x241, 0x241, 0x1, false},
    {0x243, 0x243, -0xC3, false},
    {0x244, 0x244, 0x45, false},
    {0x245, 0x245, 0x47, false},
    {0x246, 0x24E, 0x1, true},
    // Greek
    {0x370, 0x372, 0x1, true},
    {0x376, 0x376, 0x1, false},
    {0x37F, 0x37F, 0x74, false},
    {0x386, 0x386, 0x26, false},
    {0x388, 0x38A, 0x25, false},
    {0x38C, 0x38C, 0x40, false},
    {0x38E, 0x38F, 0x3F, false},
    {0x391, 0x3A1, 0x20, false},
    {0x3A3, 0x3AB, 0x20, false},
    {0x3C2, 0x3C2, 0x1, false},
    {0x3CF, 0x3CF, 0x8, false},
    {0x3D0, 0x3D0, -0x1E, false},
    {0x3D1, 0x3D1, -0x19, false},
    {0x3D5, 0x3D5, -0xF, false},
    {0x3D6, 0x3D6, -0x16, false},
    {0x3D8, 0x3EE, 0x1, true},
    {0x3F0, 0x3F0, -0x36, false},
    {0x3F1, 0x3F1, -0x30, false},
    {0x3F4, 0x3F4, -0x3C, false},
    {0x3F5, 0x3F5, -0x40, false},
    {0x3F7, 0x3F7, 0x1, false},
    {0x3F9, 0x3F9, -0x7, false},
    {0x3FA, 0x3FA, 0x1, false},
    {0x3FD, 0x3FF, -0x82, false},
    // Cyrillic
    {0x400, 0x40F, 0x50, false},
    {0x410, 0x42F, 0x20, false},
    {0x460, 0x480, 0x1, true},
    {0x48A, 0x4BE, 0x1, true},
    {0x4C0, 0x4C0, 0xF, false},
    {0x4C1, 0x4CD, 0x1, true},
    {0x4D0, 0x52E, 0x1, true},
    // Armenian
    {0x531, 0x556, 0x30, false},
    // Latin Extended Additional, Vietnamese's
    {0x1E00, 0x1E94, 0x1, true},
    {0x1E9B, 0x1E9B, -0x3A, false},
    {0x1E9E, 0x1E9E, -0x1DBF, false},
    {0x1EA0, 0x1EFE, 0x1, true},
    // fullwidth Latin
    {0xFF21, 0xFF3A, 0x20, false},
}};

// A letter of a name as those fold it; any other is itself.
inline char32_t folded(char32_t letter) {
  for (const CaseRun &run : case_runs)
    if (letter >= run.first && letter <= run.last &&
        (!run.pairs || (letter - run.first) % 2 == 0))
      return static_cast<char32_t>(static_cast<int>(letter) + run.step);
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
