#include "files/Files.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The library's parts/files: new, rename, copy and remove over a project in the sandbox,
// each line answered or refused, what it sends the engine, and what each folder shown
// holds after it, as remove is the line that deletes, where a link to a folder took the
// remove into what it links to, outside the project (F-235).

namespace VP::bench {

namespace {

// The commands in the order bind registers them, each its index.
enum Line : std::uint32_t { made, renamed, copied, removed, forced };

// The part's own folder, from which it counts the recipes; a project of one node; and
// two folders outside it, canaries a remove inside the project must leave whole.
std::filesystem::path tree(const Rows &rows) {
  return planted(rows,
                 {"recipes/vulpen/library/parts/files/view.vlp=[manifest]\nversion = 1\n",
                  "projects/p/view.vlp=[manifest]\nversion = 1\n\n[node \"spin\"]\n",
                  "projects/p/spin/spin.comp=// spin\n",
                  "outside/canary.txt=keep me\n",
                  "outside/deep/two.txt=keep me too\n",
                  "old/canary.txt=old, and kept\n"});
}

// A remove's folder in a trash, by the time it went, as <stamp>, which each run moves.
std::string unstamped(std::string text) {
  constexpr std::string_view shape = "00000000T000000Z";
  for (std::size_t at = 0; at + shape.size() <= text.size(); ++at) {
    bool stamp = true;
    for (std::size_t in = 0; in < shape.size() && stamp; ++in)
      stamp = shape[in] == '0'
                  ? std::isdigit(static_cast<unsigned char>(text[at + in])) != 0
                  : text[at + in] == shape[in];
    if (stamp)
      text.replace(at, shape.size(), "<stamp>");
  }
  return text;
}

struct Framed {
  // The part, by its full name: in VP, Files is the platform's.
  Running<::Files> node;
  FakeCommands commands;
  SandboxFiles files;
  std::filesystem::path place;
  std::filesystem::path project;
  // The project as vulpen hosts it, the view it started with.
  View view;

  explicit Framed(const Rows &rows)
      : place(tree(rows)), project(place / "projects" / "p"),
        view(Manifest::load(project / "view.vlp")) {
    node.bind.folder_path =
        (place / "recipes" / "vulpen" / "library" / "parts" / "files").string();
    node.bound();
    Manifest::refresh(view);
    commands.answer = "set";
  }
  // A line of a command, typed at the project's folder, its paths resolved as the engine
  // gives a command's <file> words: what it sent and answered, or what it refused; then
  // what each folder shown, from the sandbox's top, holds after it.
  std::string ran(Line line,
                  std::vector<std::string> words,
                  std::vector<std::string_view> shown,
                  Rows &rows) {
    FakeCall call;
    call.running = {static_cast<std::uint32_t>(line)};
    call.words = std::move(words);
    call.addressed = view;
    call.views.insert_or_assign("", view);
    call.from = project;
    call.command_port = &commands;
    call.file_port = &files;
    commands.sent.clear();
    std::string said;
    try {
      node.called(call);
      said = "answered " + show(call.replies, rows.names());
    } catch (...) {
      said = thrown();
    }
    return seen(std::format("sent {}; {}", show(commands.sent, rows.names()), said),
                shown);
  }
  // A frame of the part, after the lines before it: what each folder shown holds then.
  std::string cooked(std::vector<std::string_view> shown) {
    node.cook.file_port = &files;
    node.cooked();
    return seen("a frame", shown);
  }
  // What was said, then each folder shown; paths from the sandbox's top, and from where
  // vulpen started, which the cwd context moves, read <here>.
  std::string seen(std::string said, const std::vector<std::string_view> &shown) const {
    for (const std::string_view folder : shown)
      said += std::format("; {} holds {}", folder, tree_of(place / folder));
    const std::string from_start =
        place.lexically_proximate(std::filesystem::current_path()).generic_string();
    for (std::size_t at = said.find(from_start);
         !from_start.empty() && at != std::string::npos;
         at = said.find(from_start, at))
      said.replace(at, from_start.size(), "<here>");
    return unstamped(here(said, place));
  }
  std::string at(std::string_view path) const {
    return (project / path).string();
  }
};

// A link at a path in the sandbox to a folder in it; where the system makes none, the
// check says so, and its rows differ.
bool linked(const std::filesystem::path &target, const std::filesystem::path &link) {
  std::error_code failed;
  std::filesystem::create_directory_symlink(target, link, failed);
  return !failed;
}

} // namespace

void cases(Bench &bench) {
  // A folder in a project that is a link to a folder elsewhere lists as a folder, and
  // remove walks it: remove force puts the link in the trash, and the frame that prunes
  // the trash past 30 days deletes what the link reaches, outside the project, with no
  // line and no undo; a remove in the trash deletes it at once (F-235). The fix moves
  // these rows: the canaries outside stay whole.
  bench.check("Files.cpp/Files::remove", [](Rows &rows) {
    Framed frame(rows);
    const std::filesystem::path old =
        frame.project / ".vulpen" / "trash" / "20261101T000000Z";
    Files::make(old);
    if (!linked(frame.place / "outside", frame.project / "assets") ||
        !linked(frame.place / "old", old / "assets")) {
      rows.row("no link to a folder can be made here");
      return;
    }
    const std::vector<std::string_view> shown{"outside", "old"};
    rows.row("1 remove assets, a link to outside -> " +
             frame.ran(removed, {frame.at("assets")}, shown, rows));
    rows.row("2 remove force assets -> " +
             frame.ran(forced, {frame.at("assets")}, shown, rows));
    rows.row("3 the frame after, the trash's remove of 20261101 past 30 days -> " +
             frame.cooked(shown));
    std::string kept;
    for (const std::string &name : frame.files.list((old.parent_path()).string()))
      kept = name;
    rows.row(
        "4 remove force of assets in the trash -> " +
        frame.ran(
            forced, {(old.parent_path() / bare(kept) / "assets").string()}, shown, rows));
  });
}

} // namespace VP::bench
