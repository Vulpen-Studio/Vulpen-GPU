#include "editor/Editor.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/editor: open hands a file or a folder to whichever takes it, its
// one owner (V06): a folder to the graph by cd while a graph runs, an image to the
// preview while its images param's view runs, a file to the editor in the window while
// its window param's runs, else either to the program its program param names, in a
// window after the line that shows the panel holding the node it goes to. A word
// names a file the view holds, a path any; one that names nothing is refused, and so is
// a file that is not text, for the editor in the window: a zero byte or no UTF-8 in its
// first 8000 bytes.

namespace VP::bench {

namespace {

using Params = std::vector<std::pair<std::string, std::string>>;
using namespace std::string_literals;

// The node in view p, in a folder holding view.vlp, Main.cpp, pic.PNG, a folder sub,
// Twice.h in two nodes' folders, and a file with a zero byte, one in Latin-1 and one in
// UTF-8.
struct Framed {
  Running<Editor> node;
  FakeCommands commands;
  FakeProcesses processes;
  SandboxFiles files;
  std::filesystem::path place;

  Framed(const Rows &rows, Params params) : node(std::move(params)) {
    place = planted(rows,
                    {"view.vlp=[manifest]\n",
                     "main/Main.cpp=int main;\n",
                     "pic.PNG=",
                     "sub",
                     "one/Twice.h=",
                     "two/Twice.h=",
                     "zero.bin=ab\0cd"s,
                     "latin.txt=caf\xe9"s,
                     "utf8.txt=caf\xc3\xa9"s});
    node.bind.node_name = "edit";
    node.bound();
  }
  // The frames after a line, in which the editor takes the file it was handed, so the
  // next line finds it free.
  void settled() {
    node.cook.command_port = &commands;
    for (int frame = 0; frame < 2; ++frame)
      node.cooked();
  }
  // open with these words, the views named running, each holding the nodes named, by
  // the recipe each uses, as the editor and the viewer the params name unless they were
  // let go, the editor naming the kind of panel it sits in, editor, as the ide does,
  // unless kinds is false, and a graph's cd with them or not: what it sent, started and
  // answered, or what it refused.
  std::string opened(std::vector<std::string> words,
                     const std::vector<std::string> &running,
                     Rows &rows,
                     bool graph = false,
                     const Params &held = {{"editor", ""}, {"viewer", ""}},
                     bool kinds = true) {
    commands.listed =
        graph ? std::vector<std::string>{"cd [<folder>]"} : std::vector<std::string>{};
    commands.now =
        ""; // the start view current, the desk shown none's, as no view has desks
    FakeCall call;
    call.running = {0};
    call.words = std::move(words);
    call.addressed.file = place / "view.vlp";
    const auto node_of = [&](std::string name, std::vector<std::string> owned) {
      Node made;
      made.name = name;
      made.folder = place / name;
      made.files = std::move(owned);
      return made;
    };
    for (const std::string &view : running) {
      View &made = call.views[view];
      for (const auto &[name, recipe] : held) {
        Node &added = made.nodes.emplace_back(node_of(name, {}));
        added.recipe = recipe;
        if (kinds && name == "editor")
          added.params = {{std::string(kind_param), "editor"}};
      }
    }
    call.unfolded_view.nodes = {node_of("main", {"Main.cpp"}),
                                node_of("one", {"Twice.h"}),
                                node_of("two", {"Twice.h"})};
    call.command_port = &commands;
    call.file_port = &files;
    call.process_port = &processes;
    commands.sent.clear();
    processes.started.clear();
    std::string said;
    try {
      node.called(call);
      said = std::format("sent {}; started {}; answered {}",
                         show(commands.sent, rows.names()),
                         show(processes.started, rows.names()),
                         show(call.replies, rows.names()));
    } catch (...) {
      said = thrown();
    }
    // The paths as a person reads them, from where vulpen started, which the cwd
    // context moves: the folder in either form shows as <here>.
    const std::string shown_folder = shown(place);
    for (std::size_t at = said.find(shown_folder); at != std::string::npos;
         at = said.find(shown_folder, at))
      said.replace(at, shown_folder.size(), "<here>");
    return here(said, place);
  }
};

Params every() {
  return {{"program", "code"},
          {"window", "ide:editor"},
          {"images", "ide:viewer"},
          {"images_kind", "output"},
          {"window_kind", "editor"}};
}

} // namespace

void cases(Bench &bench) {
  bench.check("Editor.cpp/Editor::bind", [](Rows &rows) {
    for (const Params &params : {every(), Params{{"program", "code"}}}) {
      Running<Editor> node(params);
      node.bound();
      rows.row(std::format(
          "{} -> {}", show(params, rows.names()), show(node.bind.asked, rows.names())));
    }
  });

  // With the ide running, its graph too: a folder to the graph, an image to the preview,
  // a file to the editor in the window, none the view's manifest there; a word the view
  // holds once, a word it holds twice or not at all, and a path that names nothing; a
  // file while the ide names the editor's panel no kind, which open then calls text; and
  // a file with the editor let go, which asks its panel back and waits for it.
  bench.check("Editor.cpp/Editor::command", [](Rows &rows) {
    Framed frame(rows, every());
    const auto open = [&](std::vector<std::string> words, std::string_view what) {
      rows.row(std::format(
          "{} -> {}", what, frame.opened(std::move(words), {"ide"}, rows, true)));
      frame.settled();
    };
    open({(frame.place / "sub").string()}, "a folder");
    open({(frame.place / "pic.PNG").string()}, "an image, its ending in capitals");
    open({(frame.place / "main" / "Main.cpp").string()}, "a file");
    open({}, "none");
    open({"Main.cpp"}, "a word the view holds once");
    open({"Twice.h"}, "a word the view holds twice");
    open({"Gone.h"}, "a word the view holds not");
    open({(frame.place / "Gone.h").string()}, "a path that names nothing");
    open({(frame.place / "main" / "Twice.h").string()},
         "a path that names nothing, its name held elsewhere");
    open({(frame.place / "sub" / ".." / "view.vlp").string()}, "a path through ..");
    open({(frame.place / "zero.bin").string()}, "a file with a zero byte");
    open({(frame.place / "latin.txt").string()}, "a file in Latin-1");
    open({(frame.place / "utf8.txt").string()}, "a file in UTF-8");
    rows.row("a file, the ide naming no kind, the part's window_kind naming it -> " +
             frame.opened({(frame.place / "main" / "Main.cpp").string()},
                          {"ide"},
                          rows,
                          true,
                          {{"editor", ""}, {"viewer", ""}},
                          false));
    frame.settled();
    Framed bare(
        rows, {{"program", "code"}, {"window", "ide:editor"}, {"images", "ide:viewer"}});
    rows.row("a file, neither the ide nor the part naming a kind -> " +
             bare.opened({(bare.place / "main" / "Main.cpp").string()},
                         {"ide"},
                         rows,
                         true,
                         {{"editor", ""}, {"viewer", ""}},
                         false));
    rows.row(
        "a file, the editor let go, as panel close force does -> " +
        frame.opened(
            {(frame.place / "main" / "Main.cpp").string()}, {"ide"}, rows, true, {}));
    // A node inside a group, which uses no recipe, is gone once the group alone stands,
    // as a desk's preview-file once panel close output-panel let it go; one inside a
    // node using a recipe is held, as the text inside a desk's editor.
    Framed desk(rows,
                {{"program", "code"},
                 {"window", "ide:desk.editor.text"},
                 {"images", "ide:desk.viewer"},
                 {"images_kind", "output"}});
    const Params group{{"desk", ""}, {"desk.editor", "text-area"}};
    rows.row(
        "an image, its viewer gone from its group -> " +
        desk.opened({(desk.place / "pic.PNG").string()}, {"ide"}, rows, true, group));
    rows.row(
        "a file, its editor inside a node using a recipe -> " +
        desk.opened(
            {(desk.place / "main" / "Main.cpp").string()}, {"ide"}, rows, true, group));
  });

  // Two files opened in one frame while the editor is let go: panel focus asks for it
  // once, and each line waits for it, sent in the order its open came once it is back;
  // and a line dropped, said, once its node stayed away past the frames it waits.
  bench.check("Editor.cpp/Editor::cook", [](Rows &rows) {
    Framed frame(rows, every());
    for (const char *file : {"main/Main.cpp", "utf8.txt"})
      rows.row(std::format(
          "{}, the editor let go -> {}",
          file,
          frame.opened({(frame.place / file).string()}, {"ide"}, rows, true, {})));
    FakeCook &cook = frame.node.cook;
    cook.command_port = &frame.commands;
    const auto cooked = [&](std::string_view what, std::size_t frames) {
      frame.commands.sent.clear();
      cook.said.clear();
      for (std::size_t each = 0; each < frames; ++each)
        frame.node.cooked();
      rows.row(here(std::format("{} -> sent {}; said {}",
                                what,
                                show(frame.commands.sent, rows.names()),
                                show(cook.said, rows.names())),
                    frame.place));
    };
    cook.views["ide"] = {};
    cooked("a frame, the editor still away", 1);
    cook.views["ide"].nodes.emplace_back().name = "editor";
    cooked("the editor back", 1);
    cooked("a frame after, while it takes the first", 1);
    cooked("a frame after", 1);
    cooked("two frames after", 2);
    for (const char *file : {"main/Main.cpp", "utf8.txt", "main/Main.cpp"})
      rows.row(std::format(
          "{}, the editor there -> {}",
          file,
          frame.opened({(frame.place / file).string()}, {"ide"}, rows, true)));
    for (int each = 0; each < 6; ++each)
      cooked(std::format("frame {} after three opened in one", each), 1);
    frame.opened({(frame.place / "utf8.txt").string()}, {"ide"}, rows, true, {});
    cook.views["ide"] = {};
    cooked("one more let go, the editor away past the frames it waits",
           come_back_frames + 1);
  });

  // With nothing running: either to the program, none the view's folder; a program the
  // PATH lacks refused, naming the param that names another; and with the window alone
  // running, a folder refused, as the editor there opens files.
  bench.check("Editor.cpp/Editor::in_program", [](Rows &rows) {
    Framed frame(rows, every());
    rows.row("a file -> " +
             frame.opened({(frame.place / "main" / "Main.cpp").string()}, {}, rows));
    rows.row("a folder -> " + frame.opened({(frame.place / "sub").string()}, {}, rows));
    rows.row("none -> " + frame.opened({}, {}, rows));
    frame.processes.missing = "code";
    rows.row("code not on the PATH -> " + frame.opened({}, {}, rows));
    Framed window(rows, {{"program", "code"}, {"window", "ide:editor"}});
    rows.row("the window alone running, a folder -> " +
             window.opened({(window.place / "sub").string()}, {"ide"}, rows));
    rows.row("the window alone running, an image -> " +
             window.opened({(window.place / "pic.PNG").string()}, {"ide"}, rows));
  });

  // Where a file's first bytes show it is not text: none for text, ASCII or UTF-8, and a
  // character the sniffed bytes cut off, its rest past them; a zero byte, a byte going on
  // a character where one starts, a lead of five, a character cut by one that starts
  // anew, and one the file's end cuts off; and a zero byte past the bytes sniffed, which
  // shows nothing.
  bench.check("Editor.cpp/not_text_at", [](Rows &rows) {
    std::string late(sniffed_bytes, 'a');
    late += '\0';
    std::string cut(sniffed_bytes - 1, 'a');
    cut += "\xc3\xa9"s;
    for (const auto &[what, bytes] :
         std::vector<std::pair<std::string_view, std::string>>{
             {"none", ""},
             {"ASCII", "text\n"},
             {"UTF-8", "caf\xc3\xa9 \xe2\x82\xac \xf0\x9f\x98\x80"s},
             {"a zero byte", "a\0b"s},
             {"a byte going on where one starts", "a\x80"s},
             {"a lead of five", "\xf8\x88\x80\x80\x80"s},
             {"cut by one that starts anew", "\xc3z"s},
             {"a character the file's end cuts off", "caf\xc3"s},
             {"a character the sniffed bytes cut off", cut},
             {"a zero byte past those sniffed", late}}) {
      const std::optional<std::size_t> at = not_text_at(bytes);
      rows.row(std::format("{} -> {}", what, at ? std::format("at {}", *at) : "text"));
    }
  });

  // An image's ending, whatever its case.
  bench.check("Editor.cpp/image", [](Rows &rows) {
    for (const std::string_view path :
         {"a.png", "a.PNG", "a.jpeg", "a.JPG", "a.webp", "a", ".png", "a.png/b"})
      rows.row(std::format("{} -> {}", path, image(path)));
  });

  // Whether a path names a file or a folder, as its folder lists it: a file, a folder, a
  // root, ./ and a name not there.
  bench.check("Editor.cpp/named, folder", [](Rows &rows) {
    const std::filesystem::path place = planted(rows, {"f.txt=", "d"});
    SandboxFiles files;
    for (const std::filesystem::path &path : {place / "f.txt",
                                              place / "d",
                                              place / "d" / "",
                                              place / ".",
                                              place / "gone",
                                              std::filesystem::path("/")})
      rows.row(here(std::format("{} -> named {}, folder {}",
                                path.string(),
                                named(files, path),
                                folder(files, path)),
                    place));
  });
}

} // namespace VP::bench
