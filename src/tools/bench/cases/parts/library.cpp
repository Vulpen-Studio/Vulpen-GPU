#include "library/Library.cpp"

#include "runtime/Edits.h"
#include "runtime/Text.h"
#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/library: recipe make over a recipes' folder, vulpen's library by
// kind and the groups beside it, from a project's view; each line answered or refused,
// what it sends the engine, and what it leaves in the folder it wrote to, as make is the
// line that writes into the recipes, where a slip deleted a person's files (F-184) or
// saved over another group's recipe (F-193).

namespace VP::bench {

namespace {

// The commands in the order bind registers them, each its index.
enum Line : std::uint32_t { listed, dropped, synced, made };

// A recipes' folder cut down to what make reads: the part's own folder, from which it
// counts the library; vulpen's notes, a part of one data file; the shared code; an
// empty custom/; and a project of three nodes, notes a changed drop of vulpen's notes.
std::filesystem::path tree(const Rows &rows) {
  return planted(
      rows,
      {"recipes/vulpen/library/parts/library/view.vlp=[manifest]\nversion = 1\n",
       "recipes/vulpen/library/parts/notes/view.vlp=[manifest]\nversion = "
       "1\n\n[node \"notes\"]\n",
       "recipes/vulpen/library/parts/notes/notes.txt=the library's\n",
       "recipes/vulpen/library/parts/shared/Thing.h=// shared\n",
       "recipes/custom",
       "projects/p/view.vlp=[manifest]\nversion = 1\n\n[node \"zz-r\"]\n\n[node "
       "\"docs\"]\n\n[node \"notes\"]\nrecipe = notes@00000000\n",
       "projects/p/zz-r/one.txt=r one\n",
       "projects/p/zz-r/two.txt=r two\n",
       "projects/p/docs/node.txt=the node\n",
       "projects/p/notes/notes.txt=the project's\n"});
}

// Before node set gives a word again, as Edits.cpp's clear: param and image words replace
// them all, and a word given empty stays clear.
void clear(Node &node, std::string_view key) {
  if (key == "recipe")
    node.recipe.clear();
  else if (key == "operator")
    node.operator_name.clear();
  else if (key == "invocations") {
    node.invocations = 0;
    node.invocations_port.clear();
  } else if (key == "vertex_count")
    node.vertex_count = 0;
  else if (key == "instance_count")
    node.instance_count.clear();
  else if (key == "param")
    node.params.clear();
  else if (key == "image")
    node.images.clear();
  else if (key == "log")
    node.log.clear();
}

// A line library sends, run on the project as the engine's edits run it (Edits.cpp), so
// the next line reads the view it left: a node added or set, word by word through
// Edits::word, or removed with the nodes inside it and each end there; a connection
// made, a reader joining one of its name from the same port, or dropped. Refused, it
// throws, and the command that sent it fails, as a refusal fails a command.
void apply(View &view, std::string_view line) {
  const std::vector<std::string_view> word = VP::words_in(line);
  const auto key_and_value = [](std::string_view given) {
    const std::size_t equals = given.find('=');
    if (equals == std::string_view::npos)
      throw std::runtime_error(std::format("{} is not word=value", given));
    return std::pair{given.substr(0, equals), given.substr(equals + 1)};
  };
  const auto words = std::span(word);
  if (word.size() >= 3 && word[0] == "node" && word[1] == "add") {
    Node node{.name = std::string(word[2])};
    for (const std::string_view given : words.subspan(3)) {
      const auto [key, value] = key_and_value(given);
      Edits::word(node, key, value);
    }
    Edits::add(view, std::move(node));
  } else if (word.size() >= 3 && word[0] == "node" && word[1] == "set") {
    const auto node = std::ranges::find(view.nodes, word[2], &Node::name);
    if (node == view.nodes.end())
      throw std::runtime_error(std::format("no node is named {}", word[2]));
    Node changed = *node;
    for (const std::string_view given : words.subspan(3))
      clear(changed, key_and_value(given).first);
    for (const std::string_view given : words.subspan(3))
      if (const auto [key, value] = key_and_value(given); !value.empty())
        Edits::word(changed, key, value);
    *node = std::move(changed);
  } else if (word.size() == 4 && word[0] == "node" && word[1] == "remove") {
    const auto inside = [&](const Endpoint &end) { return within(end.node, word[3]); };
    for (Connection &each : view.connections)
      std::erase_if(each.to, inside);
    std::erase_if(view.connections, [&](const Connection &each) {
      return inside(each.from) || each.to.empty();
    });
    std::erase_if(view.nodes,
                  [&](const Node &each) { return within(each.name, word[3]); });
  } else if (word.size() >= 4 && word[0] == "connect") {
    Connection made{.name = std::string(word[1]), .from = Edits::endpoint(word[2])};
    const auto had = std::ranges::find(view.connections, made.name, &Connection::name);
    if (had != view.connections.end() && had->from.text() == made.from.text()) {
      made.to = had->to;
      view.connections.erase(had);
    }
    for (const std::string_view to : words.subspan(3))
      made.to.push_back(Edits::endpoint(to));
    Edits::connect(view, std::move(made));
  } else if (word.size() == 2 && word[0] == "disconnect") {
    if (std::erase_if(view.connections,
                      [&](const Connection &each) { return each.name == word[1]; }) == 0)
      throw std::runtime_error(std::format("no connection is named {}", word[1]));
  } else {
    throw std::logic_error(std::format("library sends no line {}", line));
  }
}

struct Framed {
  // The part, by its full name: in VP, Library is the platform's shared library.
  Running<::Library> node;
  FakeCommands commands;
  SandboxFiles files;
  std::filesystem::path place;
  std::filesystem::path recipes;
  // The project as the engine holds it: each line sent applied as it runs, and after a
  // command, written over its manifest and its nodes' files listed from their folders
  // again, as a typed line's change is (ViewLookup::write).
  View project;

  explicit Framed(const Rows &rows)
      : place(tree(rows)), recipes(place / "recipes"),
        project(Manifest::load(place / "projects" / "p" / "view.vlp")) {
    node.bind.folder_path =
        (recipes / "vulpen" / "library" / "parts" / "library").string();
    node.bound();
    Manifest::refresh(project);
    commands.answers = [this](std::string_view line) {
      apply(project, line);
      return std::string("set");
    };
  }
  // A line of a command at the project: what it sent and answered, or what it refused;
  // then what the folder shown, from the sandbox's top, holds after it.
  std::string
  ran(Line line, std::vector<std::string> words, std::string_view shown, Rows &rows) {
    FakeCall call;
    call.running = {static_cast<std::uint32_t>(line)};
    call.words = std::move(words);
    call.addressed = project;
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
    Manifest::save(project);
    Manifest::refresh(project);
    // As a person reads a path, from where vulpen started, which the cwd context moves.
    const std::string from_start =
        place.lexically_proximate(std::filesystem::current_path()).generic_string();
    for (std::size_t at = said.find(from_start);
         !from_start.empty() && at != std::string::npos;
         at = said.find(from_start, at))
      said.replace(at, from_start.size(), "<here>");
    return here(std::format("sent {}; {}; {} holds {}",
                            show(commands.sent, rows.names()),
                            said,
                            shown,
                            tree_of(place / shown)),
                place);
  }
};

} // namespace

void cases(Bench &bench) {
  // A node made a recipe, then made again from the drop it became: the files the node no
  // longer holds go, and what no node lists stays, a hidden file, an editor's backup and
  // auto-save; a recipe whose manifest no longer loads is written again (F-184).
  bench.check("Library.cpp/Library::make_part", [](Rows &rows) {
    Framed frame(rows);
    rows.row("zz-r, no name -> " + frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    const std::filesystem::path made_at = frame.recipes / "custom" / "zz-r";
    Files::save(made_at / ".keep", "kept\n");
    Files::save(made_at / "one.txt~", "a backup\n");
    Files::save(made_at / "#one.txt#", "unsaved\n");
    Files::save(made_at / "stray.txt", "listed\n");
    Files::remove(frame.place / "projects" / "p" / "zz-r" / "two.txt");
    rows.row("made again, two.txt gone from the node, beside it a hidden file, a backup, "
             "an auto-save and stray.txt, which the node never held -> " +
             frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    Files::save(made_at / "view.vlp", "[node \"other\"]\n");
    rows.row("made again, its view.vlp naming another node -> " +
             frame.ran(made, {"zz-r"}, "recipes/custom", rows));
  });

  // Where a recipe made goes: never into a folder that holds files and no recipe, a
  // person's own or vulpen's shared code (F-184); a name a recipe has, only for a drop of
  // it, in the group the line names, a bare name taking the one group holding it and
  // refused for two (F-193) or for vulpen's library, which only vulpen/<name> saves over.
  bench.check("Library.cpp/Library::target_of", [](Rows &rows) {
    Framed frame(rows);
    Files::save(frame.recipes / "custom" / "docs" / "notes.md", "a person's notes\n");
    rows.row("docs, custom/docs a person's folder holding no recipe -> " +
             frame.ran(made, {"docs"}, "recipes/custom", rows));
    for (const std::string_view word : {"vulpen/shared", "vulpen/library/parts/shared"})
      rows.row(std::format("zz-r {} -> {}",
                           word,
                           frame.ran(made,
                                     {"zz-r", std::string(word)},
                                     "recipes/vulpen/library/parts/shared",
                                     rows)));
    rows.row("zz-r contracts -> " +
             frame.ran(made, {"zz-r", "contracts"}, "recipes/custom", rows));
    rows.row("zz-r mine/zz-r, a group not there yet -> " +
             frame.ran(made, {"zz-r", "mine/zz-r"}, "recipes/mine", rows));
    rows.row("zz-r custom/zz-r, only mine holding zz-r -> " +
             frame.ran(made, {"zz-r", "custom/zz-r"}, "recipes/custom", rows));
    rows.row("zz-r, no name, only mine holding zz-r -> " +
             frame.ran(made, {"zz-r"}, "recipes/mine", rows));
    Files::copy(frame.recipes / "mine" / "zz-r", frame.recipes / "custom" / "zz-r");
    Files::save(frame.recipes / "custom" / "zz-r" / "notes.md", "custom's own\n");
    rows.row("zz-r mine/zz-r, custom holding zz-r too -> " +
             frame.ran(made, {"zz-r", "mine/zz-r"}, "recipes/custom", rows));
    rows.row("zz-r, no name, custom and mine holding zz-r -> " +
             frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    rows.row("docs zz-r, docs no drop of zz-r -> " +
             frame.ran(made, {"docs", "zz-r"}, "recipes/custom", rows));
    rows.row(
        "notes notes, a changed drop of vulpen's notes -> " +
        frame.ran(made, {"notes", "notes"}, "recipes/vulpen/library/parts/notes", rows));
    rows.row("notes, no name, that drop -> " +
             frame.ran(made, {"notes"}, "recipes/custom", rows));
    apply(frame.project, "node set notes recipe=notes@00000000");
    rows.row(
        "notes vulpen/notes, that drop again -> " +
        frame.ran(
            made, {"notes", "vulpen/notes"}, "recipes/vulpen/library/parts/notes", rows));
  });

  // A drop's edits are known before a file is written, so one that cannot be sent leaves
  // the view as it was; but a drop named as the view's shared code, or a recipe naming
  // a contract nowhere to read, writes its files first (F-187).
  bench.check("Library.cpp/Library::drop", [](Rows &rows) {
    Framed frame(rows);
    rows.row("notes, no name, the view holding a node notes -> " +
             frame.ran(dropped, {"notes"}, "projects/p", rows));
    for (const std::string_view name : {"shared", "contracts"})
      rows.row(std::format(
          "notes {}, no such folder in the view -> {}",
          name,
          frame.ran(dropped, {"notes", std::string(name)}, "projects/p", rows)));
    Files::save(frame.recipes / "custom" / "inc" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"inc\"]\n");
    Files::save(frame.recipes / "custom" / "inc" / "Inc.cpp",
                "// once #include \"contracts/Gone.h\"\n");
    rows.row("custom/inc, whose C++ names contracts/Gone.h in a comment -> " +
             frame.ran(dropped, {"custom/inc"}, "projects/p", rows));
  });
}

} // namespace VP::bench
