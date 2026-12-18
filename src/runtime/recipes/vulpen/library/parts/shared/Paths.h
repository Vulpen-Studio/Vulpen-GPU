#pragma once

#include "runtime/Operator.h"

#include <algorithm>
#include <filesystem>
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

// A letter of a name in its small case, as NTFS and APFS fold names, for the alphabets
// of Latin, Greek and Cyrillic, whose capitals sit at fixed steps from their small
// letters; any other is itself. The Turkish dotted and dotless i fold apart, as there.
inline char32_t folded(char32_t letter) {
  const auto between = [&](char32_t first, char32_t last) {
    return letter >= first && letter <= last;
  };
  if (between(U'A', U'Z') || (between(0xC0, 0xDE) && letter != 0xD7) ||
      (between(0x391, 0x3AB) && letter != 0x3A2) || between(0x410, 0x42F))
    return letter + 0x20;
  if (between(0x400, 0x40F))
    return letter + 0x50;
  if (letter == 0x386 || letter == 0x38C) // Greek capitals with an accent: Ά, Ό
    return letter == 0x386 ? 0x3AC : 0x3CC;
  if (between(0x388, 0x38A) || between(0x38E, 0x38F)) // Έ Ή Ί, Ύ Ώ
    return letter + (letter < 0x38E ? 0x25 : 0x3F);
  if ((between(0x100, 0x12F) || between(0x132, 0x137) || between(0x14A, 0x177)) &&
      letter % 2 == 0)
    return letter + 1;
  if ((between(0x139, 0x148) || between(0x179, 0x17E)) && letter % 2 == 1)
    return letter + 1;
  if (letter == 0x178)
    return 0xFF;
  return letter == 0x3C2 ? 0x3C3 : letter; // a word's last sigma, ς, is σ
}

// The letter UTF-8 holds at at, past which at moves; a byte that starts none is itself,
// so a name in no encoding is read byte by byte.
inline char32_t letter_at(std::string_view name, std::size_t &at) {
  const auto lead = static_cast<unsigned char>(name[at++]);
  const std::size_t more = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
  if (more == 0 || at + more > name.size())
    return lead;
  char32_t letter = lead & (0x3F >> more);
  for (std::size_t next = 0; next < more; ++next) {
    const auto byte = static_cast<unsigned char>(name[at + next]);
    if ((byte & 0xC0) != 0x80)
      return lead;
    letter = (letter << 6) | (byte & 0x3F);
  }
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
