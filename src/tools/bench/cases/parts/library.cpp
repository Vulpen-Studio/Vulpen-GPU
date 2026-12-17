#include "library/Library.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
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

struct Framed {
  // The part, by its full name: in VP, Library is the platform's shared library.
  Running<::Library> node;
  FakeCommands commands;
  SandboxFiles files;
  std::filesystem::path place;
  std::filesystem::path recipes;
  // The recipe each node set a line sent gave a node, as the engine's edit would.
  std::map<std::string, std::string, std::less<>> given;

  explicit Framed(const Rows &rows) : place(tree(rows)), recipes(place / "recipes") {
    node.bind.folder_path =
        (recipes / "vulpen" / "library" / "parts" / "library").string();
    node.bound();
    commands.answer = "set";
  }
  // The project as the engine holds it once a line's edits applied: its manifest read
  // again, each node's files listed from its folder, and the recipe each node set gave.
  View project() const {
    View view = Manifest::load(place / "projects" / "p" / "view.vlp");
    Manifest::refresh(view);
    for (Node &held : view.nodes)
      if (const auto found = given.find(held.name); found != given.end())
        held.recipe = found->second;
    return view;
  }
  // A line of a command at the project: what it sent and answered, or what it refused;
  // then what the folder shown, from the recipes' folder, holds after it.
  std::string
  ran(Line line, std::vector<std::string> words, std::string_view shown, Rows &rows) {
    FakeCall call;
    call.running = {static_cast<std::uint32_t>(line)};
    call.words = std::move(words);
    call.addressed = project();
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
    constexpr std::string_view set = "node set ";
    constexpr std::string_view recipe = "recipe=";
    for (const std::string &sent : commands.sent)
      if (const std::size_t blank = sent.find(' ', set.size()), word = sent.find(recipe);
          sent.starts_with(set) && blank != std::string::npos &&
          word != std::string::npos)
        given[sent.substr(set.size(), blank - set.size())] =
            sent.substr(word + recipe.size());
    return here(std::format("sent {}; {}; {} holds {}",
                            show(commands.sent, rows.names()),
                            said,
                            shown,
                            tree_of(recipes / shown)),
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
    rows.row("zz-r, no name -> " + frame.ran(made, {"zz-r"}, "custom", rows));
    const std::filesystem::path made_at = frame.recipes / "custom" / "zz-r";
    Files::save(made_at / ".keep", "kept\n");
    Files::save(made_at / "one.txt~", "a backup\n");
    Files::save(made_at / "#one.txt#", "unsaved\n");
    Files::save(made_at / "stray.txt", "listed\n");
    Files::remove(frame.place / "projects" / "p" / "zz-r" / "two.txt");
    rows.row("made again, two.txt gone from the node, beside it a hidden file, a backup, "
             "an auto-save and stray.txt, which the node never held -> " +
             frame.ran(made, {"zz-r"}, "custom", rows));
    Files::save(made_at / "view.vlp", "[node \"other\"]\n");
    rows.row("made again, its view.vlp naming another node -> " +
             frame.ran(made, {"zz-r"}, "custom", rows));
  });

  // Where a recipe made goes: never into a folder that holds files and no recipe, a
  // person's own or vulpen's shared code (F-184); a name a recipe has, only for a drop of
  // it, in the group the line names, a bare name taking the one group holding it and
  // refused for two (F-193) or for vulpen's library, which only vulpen/<name> saves over.
  bench.check("Library.cpp/Library::target_of", [](Rows &rows) {
    Framed frame(rows);
    Files::save(frame.recipes / "custom" / "docs" / "notes.md", "a person's notes\n");
    rows.row("docs, custom/docs a person's folder holding no recipe -> " +
             frame.ran(made, {"docs"}, "custom", rows));
    for (const std::string_view word : {"vulpen/shared", "vulpen/library/parts/shared"})
      rows.row(std::format(
          "zz-r {} -> {}",
          word,
          frame.ran(
              made, {"zz-r", std::string(word)}, "vulpen/library/parts/shared", rows)));
    rows.row("zz-r contracts -> " +
             frame.ran(made, {"zz-r", "contracts"}, "custom", rows));
    rows.row("zz-r mine/zz-r, a group not there yet -> " +
             frame.ran(made, {"zz-r", "mine/zz-r"}, "mine", rows));
    rows.row("zz-r custom/zz-r, only mine holding zz-r -> " +
             frame.ran(made, {"zz-r", "custom/zz-r"}, "custom", rows));
    rows.row("zz-r, no name, only mine holding zz-r -> " +
             frame.ran(made, {"zz-r"}, "mine", rows));
    Files::copy(frame.recipes / "mine" / "zz-r", frame.recipes / "custom" / "zz-r");
    Files::save(frame.recipes / "custom" / "zz-r" / "notes.md", "custom's own\n");
    rows.row("zz-r mine/zz-r, custom holding zz-r too -> " +
             frame.ran(made, {"zz-r", "mine/zz-r"}, "custom", rows));
    rows.row("zz-r, no name, custom and mine holding zz-r -> " +
             frame.ran(made, {"zz-r"}, "custom", rows));
    rows.row("docs zz-r, docs no drop of zz-r -> " +
             frame.ran(made, {"docs", "zz-r"}, "custom", rows));
    rows.row("notes notes, a changed drop of vulpen's notes -> " +
             frame.ran(made, {"notes", "notes"}, "vulpen/library/parts/notes", rows));
    rows.row("notes, no name, that drop -> " +
             frame.ran(made, {"notes"}, "custom", rows));
    frame.given.erase("notes");
    rows.row(
        "notes vulpen/notes, that drop again -> " +
        frame.ran(made, {"notes", "vulpen/notes"}, "vulpen/library/parts/notes", rows));
  });
}

} // namespace VP::bench
