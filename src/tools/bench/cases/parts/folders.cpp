#include "folders/Folders.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/folders: the folders and files under its root as the rows of a
// tree, folders first, under an open folder what it holds a level further in, each in
// its kind's role; on a folder the line that opens it, or shuts it with the folders in
// it, on a file open with its whole path; only the rows in view, inside the area by the
// list's frame and the bars, as the wheel over the area scrolls them, and from the first
// column in view, as it scrolls them across, turned sideways or with shift held; the
// thumbs of the bars while a row, or a row's end, does not show, which a press on a
// track holds; listed again every 120 frames; the file the editor in focus shows lit;
// on each row the menu a right press opens, a file's or a folder's, by its whole path,
// none for a path holding a blank; a root that shows nothing, or a folder the open param
// names that shows nowhere, named in the log; and tree show, which opens the folders
// down to a path by the line a press sends, shows the panel, and lights the row, in
// view once the bind the line brings lists it.

namespace VP::bench {

namespace {

using Params = std::vector<std::pair<std::string, std::string>>;
using worlds::connection;

// Two folders, one holding a folder of its own, a hidden folder, and files of four kinds.
std::vector<std::string> tree() {
  return {"src/runtime/Run.cpp=",
          "src/main.cpp=",
          "docs/a.md=",
          ".git/HEAD=",
          "README.md=",
          "run.sh=",
          "LICENSE="};
}

// An editor, by the text node's name, showing a file, as a text part is one.
class Showing final : public VP_VIEW::Editor {
public:
  Showing(std::string name, std::string file)
      : _name(std::move(name)), _file(std::move(file)) {}

  const std::string &name() const override {
    return _name;
  }
  bool holds(std::string_view path) const override {
    return path == _file;
  }
  std::size_t count() const override {
    return 1;
  }
  std::string_view shown() const override {
    return _file;
  }
  bool changed() const override {
    return false;
  }
  void show(FilePort &, std::string_view, File) override {}
  void write(Call &, bool) override {}
  void close(Call &, std::string_view, bool) override {}
  void close_beside(Call &, std::string_view, VP_VIEW::Beside) override {}
  void find(Call &) override {}
  void move(std::string_view, std::string_view) override {}
  std::span<const std::string> rows() const override {
    return {};
  }
  std::pair<std::size_t, std::size_t> caret() const override {
    return {};
  }
  void
  reveal(FilePort &, std::string_view, std::size_t, std::size_t, std::size_t) override {}

private:
  std::string _name;
  std::string _file;
};

// The rows handed on, each its label, its role, whether lit, its line, and its menu's.
std::string rows_of(const VP_VIEW::Items &items) {
  std::string text;
  for (const VP_VIEW::Item &item : items)
    text.append(text.empty() ? "" : " | ")
        .append(std::format("{} ({}{}) {}; {}",
                            escaped(item.label),
                            item.role ? VP_VIEW::role_names[*item.role] : "no role",
                            item.current ? ", lit" : "",
                            item.command,
                            item.menu.empty() ? "no menu" : item.menu));
  return text.empty() ? "no rows" : text;
}

// The node as the ide's view names it, its font's cell 8 by 16 pixels, and its area 200
// by 82 at 10, 20, so its rows keep 4 pixels from each edge, and the bars' 10 more from
// the right and the bottom: 4 rows fit, and 22 columns.
struct Framed {
  Running<Folders> node;
  FakeInput input;

  explicit Framed(Params params) : node(std::move(params)) {
    node.bind.node_name = "ide.tree.folders";
    node.bind.view_named = "ide";
    area({200, 82});
    node.port<VP_VIEW::Metrics>("font").font.cell = {8, 16};
  }
  void area(glm::uvec2 extent) {
    node.port<VP_VIEW::Rect>("area") = {.offset = {10, 20}, .extent = extent};
  }
  // Its editors and the keys' typed connected, so the file the editor in focus shows is
  // lit.
  void connected() {
    node.bind.in_view.connections = {
        connection("editors", "ide.editor.text.editors", {"ide.tree.folders.editors"}),
        connection("typed", "ide.keys.typed", {"ide.tree.folders.typed"})};
  }
  void bound() {
    node.bound();
    node.cook.file_port = &node.files;
    node.cook.input_port = &input;
  }
  // The thumbs the frame drew, as the upload holds them.
  std::vector<VP_VIEW::Rect> thumbs() {
    const std::span<const std::byte> bytes =
        std::span(node.cook.written[0]).first(node.cook.used[0] * sizeof(VP_VIEW::Rect));
    const auto *first = reinterpret_cast<const VP_VIEW::Rect *>(bytes.data());
    return {first, first + node.cook.used[0]};
  }
};

Event pointer(glm::vec2 at) {
  return {.kind = Event::Kind::pointer, .at = at};
}

Event wheel(float turn) {
  return {.kind = Event::Kind::wheel, .turn = {0.0f, turn}};
}

Event sideways(float turn) {
  return {.kind = Event::Kind::wheel, .turn = {turn, 0.0f}};
}

Event shift(bool down) {
  return {.kind = Event::Kind::key, .down = down, .name = "shift"};
}

Event left(bool down) {
  return {.kind = Event::Kind::button, .down = down, .name = "left"};
}

// A param given anew, as a line sets it, in place of the one given before.
void set(Params &params, std::string key, std::string value) {
  std::erase_if(params, [&](const auto &param) { return param.first == key; });
  params.emplace_back(std::move(key), std::move(value));
}

} // namespace

void cases(Bench &bench) {
  // What it asks for, and its tab, named for the root: from the node's folder, or with
  // no root the folder of its view; the editors and typed only where a connection brings
  // them.
  bench.check("Folders.cpp/Folders::bind", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, tree());
    const auto bound = [&](Framed &frame, std::string_view what) {
      frame.node.bind.folder_path = (folder / "ide" / "tree").string();
      frame.node.bind.in_view.file = folder / "views" / "ide" / "view.vlp";
      frame.bound();
      rows.row(
          here(std::format("{} -> {}; tabs {}",
                           what,
                           show(frame.node.bind.asked, rows.names()),
                           show(frame.node.port<VP_VIEW::Items>("tabs"), rows.names())),
               folder));
    };
    Framed rooted({{"root", "../../src/"}, {"open", "runtime"}});
    bound(rooted, "root ../../src/, open runtime");
    Framed unrooted(Params{});
    bound(unrooted, "no root");
    Framed connected({{"root", "../../src"}});
    connected.connected();
    bound(connected, "its editors and typed connected");
  });

  bench.check("Folders.cpp/Folders::cook", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, tree());
    const auto step = [&](Framed &frame,
                          std::uint64_t at,
                          std::string_view what,
                          std::vector<Event> events = {}) {
      frame.input.given = std::move(events);
      frame.node.cook.frame = at;
      frame.node.cook.said.clear();
      frame.node.cooked();
      rows.row(
          here(std::format("{} -> {}; place {}; thumbs {}; logged {}",
                           what,
                           rows_of(frame.node.port<VP_VIEW::Items>("rows")),
                           show(frame.node.port<VP_VIEW::Rect>("place"), rows.names()),
                           show(frame.thumbs(), rows.names()),
                           show(frame.node.cook.said, rows.names())),
               folder));
    };
    Framed shut({{"root", folder.string()}});
    shut.bound();
    step(shut, 0, "all shut");
    // Nine rows, of which 4 fit: the wheel outside the area scrolls none, a step down
    // over it 3, and two more as far as the last row shows at the bottom.
    Framed open({{"root", folder.string()}, {"open", "src/runtime,src,nope"}});
    open.bound();
    step(open, 0, "src and src/runtime open, and nope");
    step(open, 1, "the frame after");
    step(open, 2, "the wheel turned off the area", {pointer({0, 0}), wheel(-1)});
    step(open, 3, "a step down over it", {pointer({50, 50}), wheel(-1)});
    step(open, 4, "two more", {wheel(-1), wheel(-1)});
    // Five columns of the widest row's 15 fit: turned sideways, the wheel scrolls 3, with
    // shift held a step down does, and two more go as far as the row's end shows, where
    // a row scrolled past whole keeps a blank. A press on the track before the thumb
    // takes the thumb's middle there, and a drag moves it; let go, it stays.
    Framed narrow({{"root", folder.string()}, {"open", "src/runtime,src"}});
    narrow.area({60, 82});
    narrow.bound();
    step(narrow, 0, "5 of 15 columns fit");
    step(narrow,
         1,
         "the wheel turned sideways over it",
         {pointer({30, 50}), sideways(-1)});
    step(
        narrow, 2, "a step down with shift held", {shift(true), wheel(-1), shift(false)});
    step(narrow, 3, "two more across", {sideways(-1), sideways(-1)});
    step(narrow,
         4,
         "a press on the across track's start",
         {pointer({12, 95}), left(true)});
    step(narrow, 5, "dragged right", {pointer({35, 95})});
    step(narrow, 6, "let go, then moved", {left(false), pointer({58, 95})});
    step(narrow, 7, "a press low on the down track", {pointer({65, 100}), left(true)});
    step(narrow, 8, "let go", {left(false)});
    Files::save(folder / "src" / "new.h", "");
    step(open, 119, "a file made, before the next listing");
    step(open, 120, "at the next listing");
    // The file the editor in focus shows, or the editor in focus last; with none in
    // focus yet, the last of the chain, the head that added itself to those before it.
    Showing other("ide.editor2.text", (folder / "src" / "main.cpp").string());
    Showing head("ide.editor.text", (folder / "README.md").string());
    Framed lit({{"root", folder.string()}, {"open", "src"}});
    lit.area({200, 168});
    lit.connected();
    lit.node.port<VP_VIEW::Editors>("editors") = {&other, &head};
    lit.bound();
    step(lit, 0, "no editor in focus");
    lit.node.port<VP_VIEW::Typed>("typed").focus = "ide.editor2.text";
    step(lit, 1, "the other editor in focus");
    lit.node.port<VP_VIEW::Typed>("typed").focus = "ide.terminal.command-line";
    step(lit, 2, "the terminal in focus");
    lit.area({6, 6});
    step(lit, 3, "an area too small for a row");
    lit.area({200, 168});
    step(lit, 4, "the area back");
    lit.node.port<VP_VIEW::Metrics>("font").font.cell = {0, 0};
    step(lit, 5, "no font yet");
    Framed gone({{"root", (folder / "gone").string()}});
    gone.bound();
    step(gone, 0, "a root not there");
    Files::save(folder / "spaced" / "a b.txt", "");
    Framed spaced({{"root", (folder / "spaced").string()}});
    spaced.bound();
    step(spaced, 0, "a file whose name holds a blank");
    // More files than it lists: scrolled as far as it goes, the last row is the 4096th.
    for (std::size_t index = 0; index < 4100; ++index)
      Files::save(folder / "many" / std::format("f{:04}", index), "");
    Framed many({{"root", (folder / "many").string()}});
    many.bound();
    step(many, 0, "4100 files, scrolled to the end", {pointer({50, 50}), wheel(-2000)});
    // Bound again once src/old went, as a rename or a remove binds a view again, the
    // param still names it, which no hand misspelled: no warning names it. A name the
    // param gives anew that no row shows, one does.
    Files::save(folder / "src" / "old" / "a.txt", "");
    Framed went({{"root", folder.string()}, {"open", "src,src/old"}});
    went.bound();
    step(went, 0, "src and src/old open");
    Files::remove(folder / "src" / "old" / "a.txt"); // and src/old, left empty
    went.bound();
    step(went, 1, "src/old gone, bound again");
    set(went.node.bind.params, "open", "src,src/old,typo");
    went.bound();
    step(went, 2, "typo named anew");
  });

  // tree show with a word, typed where given: what it sent and answered, or what it
  // refused; then, the open param its line set bound as the engine binds it, the rows a
  // frame shows.
  bench.check("Folders.cpp/Folders::command", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, tree());
    Framed frame({{"root", folder.string()}});
    frame.bound();
    frame.node.cooked();
    FakeCommands commands;
    std::uint64_t at = 0;
    const auto cooked = [&](std::string_view what, std::string_view said) {
      frame.node.cook.frame = ++at;
      frame.node.cooked();
      rows.row(here(std::format("{} -> {}; rows {}",
                                what,
                                said,
                                rows_of(frame.node.port<VP_VIEW::Items>("rows"))),
                    folder));
    };
    const auto shown =
        [&](std::string_view what, std::string word, std::filesystem::path from = {}) {
          FakeCall call;
          call.words = {std::move(word)};
          call.from = std::move(from);
          call.command_port = &commands;
          call.file_port = &frame.node.files;
          commands.sent.clear();
          std::string said;
          try {
            frame.node.called(call);
            said = std::format("sent {}; answered {}",
                               show(commands.sent, rows.names()),
                               show(call.replies, rows.names()));
          } catch (...) {
            said = thrown();
          }
          constexpr std::string_view open_line = "ide: param set ide.tree.folders open ";
          for (const std::string &line : commands.sent)
            if (line.starts_with(open_line)) {
              set(frame.node.bind.params, "open", line.substr(open_line.size()));
              frame.bound();
            }
          cooked(what, said);
        };
    shown("a file two shut folders down",
          (folder / "src" / "runtime" / "Run.cpp").string());
    shown("the last row, its folder the root", (folder / "run.sh").string());
    shown("a folder, typed where it is", "runtime", folder / "src");
    shown("a path outside the root", (folder / ".." / "elsewhere").string());
    shown("the root", folder.string());
    shown("a path naming nothing", (folder / "src" / "nope.cpp").string());
    // Narrow, the row's name brought into view across too; with no room for a row, as a
    // panel hidden, it waits for room.
    frame.area({60, 82});
    shown("narrow, a file deep down", (folder / "src" / "runtime" / "Run.cpp").string());
    frame.area({6, 6});
    shown("no room, a folder at the top", (folder / "docs").string());
    frame.area({200, 82});
    cooked("room again", "nothing called");
  });
}

} // namespace VP::bench
