#include "shared/Paths.h"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

// The library's shared/Paths.h: where the names a file says lead, as the relations part
// follows a manifest's recipes and a source's includes. The files are a project and a
// library's parts and components in the sandbox, read through the file port over them,
// which here counts what it lists and refuses a folder its owner keeps closed.

namespace VP::bench {

namespace {

// The sandbox's files through SandboxFiles, but a folder named closed, which it refuses
// to list, as the file port refuses a folder it may not read.
class Watched final : public FilePort {
public:
  std::size_t lists = 0;

  std::string_view text(File file) override {
    return _files.text(file);
  }
  void save(File file, std::string_view text) override {
    _files.save(file, text);
  }
  std::string read(std::string_view file) override {
    return _files.read(file);
  }
  void save(std::string_view file, std::string_view text) override {
    _files.save(file, text);
  }
  void remove(std::string_view file) override {
    _files.remove(file);
  }
  std::vector<std::string> list(std::string_view folder) override {
    ++lists;
    if (std::filesystem::path(folder).filename() == "closed")
      throw std::runtime_error(std::format("{}: permission denied", folder));
    return _files.list(folder);
  }
  void copy(std::string_view from, std::string_view to) override {
    _files.copy(from, to);
  }
  void rename(std::string_view from, std::string_view to) override {
    _files.rename(from, to);
  }
  void save(const View &view, std::string_view file) override {
    _files.save(view, file);
  }
  View manifest(std::string_view file) override {
    return _files.manifest(file);
  }
  void make(std::string_view folder) override {
    _files.make(folder);
  }
  std::span<const Moved> moved() const override {
    return _files.moved();
  }
  std::uint64_t version(File file) override {
    return _files.version(file);
  }
  std::string first_bytes(std::string_view file, std::size_t most) override {
    return _files.first_bytes(file, most);
  }
  bool linked(std::string_view path) override {
    return _files.linked(path);
  }
  View as_written(std::string_view file) override {
    return _files.as_written(file);
  }

private:
  SandboxFiles _files;
};

// A project beside a library, as a checkout holds them, and a folder closed to others,
// in a folder of their own, as the sandbox's own folders differ by context.
std::filesystem::path planted_tree(const Rows &rows) {
  const std::filesystem::path root = rows.root() / "tree";
  for (const std::string_view file : {"projects/a/view.vlp",
                                      "projects/a/node/Node.frag",
                                      "projects/a/node/Node.glsl",
                                      "projects/a/node/inner/Inner.vert",
                                      "projects/a/contracts/Spin.h",
                                      "library/parts/image/view.vlp",
                                      "library/parts/list/view.vlp",
                                      "library/components/ide/view.vlp",
                                      "library/postfx/haze/view.vlp",
                                      "library/parts/moved/kept/state.log",
                                      "library/ide/moved/view.vlp",
                                      "library/parts/left/kept/state.log",
                                      "projects/a/parts/own/view.vlp",
                                      "closed/secret.txt"})
    Files::save((root / file).string(), "");
  return root;
}

std::string shown_names(const std::vector<std::string> &names, Names &table) {
  return show(names, table);
}

} // namespace

void cases(Bench &bench) {
  bench.check("Paths.h/names_in", [](Rows &rows) {
    const std::filesystem::path root = planted_tree(rows);
    Watched files;
    for (const std::string_view folder :
         {"projects/a", "projects/a/node", "projects/a/view.vlp", "gone", "closed", "."})
      rows.row(std::format(
          "{} -> {}",
          folder,
          shown_names(names_in(files, (root / folder).string()), rows.names())));
  });

  // A file, a folder and what is neither, by their names, by a path with a / after it or
  // a . or .. in it, and the root, which no folder lists.
  bench.check("Paths.h/listed_file, listed_folder and listed_path", [](Rows &rows) {
    const std::filesystem::path root = planted_tree(rows);
    Watched files;
    const auto row = [&](std::string_view said, const std::filesystem::path &path) {
      rows.row(std::format("{} -> file {}, folder {}, either {}",
                           said,
                           listed_file(files, path),
                           listed_folder(files, path),
                           listed_path(files, path)));
    };
    for (const std::string_view path : {"projects/a/view.vlp",
                                        "projects/a/view.vlp/",
                                        "projects/a/node",
                                        "projects/a/node/",
                                        "projects/a/node/.",
                                        "projects/a/node/inner/..",
                                        "projects/a/gone",
                                        "gone/view.vlp",
                                        "closed"})
      row(path, root / path);
    row("the root", root.root_path());
  });

  // A folder in a folder, and one linked, whose own files stay.
  bench.check("Paths.h/remove_all", [](Rows &rows) {
    const std::filesystem::path root = planted_tree(rows);
    Watched files;
    std::error_code failed;
    std::filesystem::create_directory_symlink(
        root / "library", root / "projects/a/lent", failed);
    if (failed)
      throw std::runtime_error("no link to a folder can be made here");
    remove_all(files, root / "projects/a");
    rows.row(std::format(
        "projects/a, a link to library in it -> projects/a {}, library {}",
        listed_folder(files, root / "projects/a") ? "there" : "gone",
        shown_names(names_in(files, (root / "library").string()), rows.names())));
  });

  // The nearest folder up that holds .git, a folder or a worktree's file. A folder with
  // none in the planted tree finds none there: what lies above the tree is the
  // sandbox's own, a checkout's in one run and none in another.
  bench.check("Paths.h/repository_top", [](Rows &rows) {
    const std::filesystem::path root = planted_tree(rows);
    Watched files;
    const auto top = [&](std::string_view folder) {
      const std::optional<std::filesystem::path> found =
          repository_top(files, root / folder);
      const std::filesystem::path below =
          found ? found->lexically_relative(root) : std::filesystem::path();
      return below.empty() || *below.begin() == ".." ? std::string("none in the tree")
                                                     : below.generic_string();
    };
    Files::make((root / "projects/a/.git").string());
    for (const std::string_view folder : {"projects/a",
                                          "projects/a/node/inner",
                                          "projects/a/gone",
                                          "library/parts/image"})
      rows.row(std::format("a folder .git in projects/a: {} -> {}", folder, top(folder)));
    Files::save((root / "library/.git").string(), "gitdir: elsewhere\n");
    for (const std::string_view folder : {"library/parts/image", "library", "projects/a"})
      rows.row(std::format("a file .git in library: {} -> {}", folder, top(folder)));
    // Both taken back, so the case run again starts from the tree as planted.
    Files::remove(root / "projects/a/.git");
    Files::remove(root / "library/.git");
  });

  bench.check("Paths.h/Listed::Listed", [](Rows &rows) {
    Watched files;
    std::map<std::string, std::vector<std::string>> names;
    const Listed listed(files, names);
    rows.row(std::format("made: {} folders kept, {} listed", names.size(), files.lists));
  });
  bench.check("Paths.h/Listed::names", [](Rows &rows) {
    const std::filesystem::path root = planted_tree(rows);
    Watched files;
    std::map<std::string, std::vector<std::string>> names;
    Listed listed(files, names);
    for (const std::string_view folder :
         {"projects/a", "projects/a", "gone", "gone", "closed"}) {
      const std::vector<std::string> &held = listed.names((root / folder).string());
      rows.row(std::format("{} -> {}; {} listed, {} kept",
                           folder,
                           shown_names(held, rows.names()),
                           files.lists,
                           names.size()));
    }
  });
  bench.check("Paths.h/Listed::there", [](Rows &rows) {
    const std::filesystem::path root = planted_tree(rows);
    Watched files;
    std::map<std::string, std::vector<std::string>> names;
    Listed listed(files, names);
    for (const std::string_view path : {"projects/a/view.vlp",
                                        "projects/a/node",
                                        "projects/a/node/",
                                        "projects/a/gone",
                                        "gone/a",
                                        "closed/secret.txt",
                                        "projects",
                                        "."})
      rows.row(std::format("{} -> {}", path, listed.there(root / path)));
    rows.row(std::format("{} folders listed", files.lists));
  });

  bench.check("Paths.h/resolved", [](Rows &rows) {
    const std::filesystem::path root = planted_tree(rows);
    Watched files;
    std::map<std::string, std::vector<std::string>> names;
    Listed listed(files, names);
    const std::filesystem::path from = root / "projects/a/node/inner";
    for (const std::string_view name : {"Inner.vert",
                                        "Node.glsl",
                                        "../Node.glsl",
                                        "contracts/Spin.h",
                                        "node",
                                        "node/",
                                        "inner//",
                                        "../../a/view.vlp",
                                        "../../../..",
                                        "gone.h",
                                        "",
                                        "/",
                                        ".",
                                        "..",
                                        "projects/a/view.vlp"})
      for (const bool climbs : {false, true}) {
        const std::string found = resolved(listed, from, name, climbs);
        rows.row(std::format("{}{} -> {}",
                             escaped(name),
                             climbs ? ", climbing" : "",
                             escaped(here(found, root))));
      }
  });

  bench.check("Paths.h/recipe", [](Rows &rows) {
    const std::filesystem::path root = planted_tree(rows);
    Watched files;
    std::map<std::string, std::vector<std::string>> names;
    Listed listed(files, names);
    for (const std::string_view name : {"image",
                                        "list",
                                        "ide",
                                        "haze",
                                        "own",
                                        "moved",
                                        "left",
                                        "gone",
                                        "image@1a2b",
                                        ""})
      rows.row(
          std::format("{} from projects/a -> {}",
                      escaped(name),
                      escaped(here(recipe(listed, root / "projects/a", name), root))));
  });

  // Names one on Windows' and macOS' file systems, which fold every letter with a case:
  // Über beside über too, not A-Z alone (F-360). The Turkish i, ß and a letter written as
  // its base and accent stay apart, as noted; a byte UTF-8 reads as no letter is one only
  // with itself, never a Latin-1 letter.
  bench.check("Paths.h/same_name", [](Rows &rows) {
    const std::vector<std::pair<std::string_view, std::string_view>> pairs{
        {"foo.cpp", "FOO.CPP"},
        {"\xc3\xbc"
         "ber.frag",
         "\xc3\x9c"
         "ber.frag"},
        {"\xc3\x89t\xc3\xa9", "\xc3\xa9t\xc3\xa9"},
        {"\xc5\xb8", "\xc3\xbf"},
        {"\xc5\x81\xc3\xb3"
         "d\xc5\xba",
         "\xc5\x82\xc3\xb3"
         "d\xc5\xba"},
        {"\xce\xa3\xce\xbf\xcf\x86\xce\xaf\xce\xb1",
         "\xcf\x83\xce\xbf\xcf\x86\xce\xaf\xce\xb1"},
        {"\xcf\x82", "\xce\xa3"},
        {"\xce\x86\xce\x8f", "\xce\xac\xcf\x8e"},
        {"\xd0\x9c\xd0\xbe\xd1\x81\xd0\xba\xd0\xb2\xd0\xb0",
         "\xd0\xbc\xd0\xbe\xd1\x81\xd0\xba\xd0\xb2\xd0\xb0"},
        {"\xd0\x81\xd0\xb6", "\xd1\x91\xd0\xb6"},
        {"\xc4\xb0", "i"},
        {"\xc3\x9f", "ss"},
        {"\xc3\xa9", "e\xcc\x81"},
        {"\xc3\xa9", "\xc3\xa8"},
        {"foo", "foobar"},
        {"\xff", "\xff"},
        {"a\xc3", "A\xc3"},
        {"", ""},
        {"\xc4\x8c", "\xc4\x8d"},
        {"\xc5\x90", "\xc5\x91"},
        {"\xc5\xa0", "\xc5\xa1"},
        {"\xc5\xbd", "\xc5\xbe"},
        {"\xce\x88", "\xce\xad"},
        {"\xd2\x90", "\xd2\x91"},
        {"\xc8\x98", "\xc8\x99"},
        {"\xe1\xba\xa0", "\xe1\xba\xa1"},
        {"\xd4\xb1", "\xd5\xa1"},
        {"\xef\xbc\xa1", "\xef\xbd\x81"},
        {"\xc2\xb5", "\xce\x9c"},
        {"\xc5\xbf", "S"},
        {"\xc3\x97", "\xc3\xb7"},
        {"x\xc3", "x\xc3\xa3"},
        {"\xc3"
         "A",
         "\xc3"
         "a"},
        {"\xc1\x81", "a"},
        {"\xf8\x90\x80\x80", "\xf0\x90\x80\x80"},
        {"\xb5", "\xce\xbc"},
        {"\xc6\xa0n", "\xc6\xa1n"},
        {"\xc6\xafu", "\xc6\xb0u"},
        {"\xc6\x8f", "\xc9\x99"},
        {"\xc7\x84", "\xc7\x86"},
        {"\xe1\xba\x9e", "\xc3\x9f"},
    };
    for (const auto &[one, other] : pairs)
      rows.row(std::format(
          "{} {} -> {}", escaped(one), escaped(other), same_name(one, other)));
    // The whole table, each letter that folds by its fold, so a change to any run moves
    // this row.
    std::string table;
    std::size_t count = 0;
    for (char32_t letter = 0; letter < 0x110000; ++letter)
      if (const char32_t fold = folded(letter); fold != letter) {
        table += std::format("{:x}>{:x} ",
                             static_cast<std::uint32_t>(letter),
                             static_cast<std::uint32_t>(fold));
        ++count;
      }
    rows.row(std::format("every fold: {} letters -> {}", count, table));
  });
}

} // namespace VP::bench
