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

// The library's ide/library: recipe make over a recipes' folder, vulpen's library by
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

// Vulpen's part probe, which counts its invocations by its port rays, its C++ and shader
// including a contract of the library and its C++ the library's shared code; its folder.
std::filesystem::path plant_probe(const std::filesystem::path &recipes) {
  const std::filesystem::path library = recipes / "vulpen" / "library";
  const std::filesystem::path probe = library / "parts" / "probe";
  Files::save(probe / "view.vlp",
              "[manifest]\nversion = 1\n\n[node \"probe\"]\ninvocations = rays\n");
  Files::save(probe / "probe.comp", "#include \"contracts/Sample.glsl\"\n// one\n");
  Files::save(probe / "Probe.cpp",
              "#include \"contracts/Sample.h\"\n#include \"shared/Thing.h\"\n");
  Files::save(library / "contracts" / "Sample.h", "// sample one\n");
  Files::save(library / "contracts" / "Sample.glsl", "// sample one\n");
  return probe;
}

// Vulpen's component pair: two uses of notes, the one's port joined to the other's.
void plant_pair(const std::filesystem::path &recipes) {
  Files::save(
      recipes / "vulpen" / "library" / "components" / "pair" / "view.vlp",
      "[manifest]\nversion = 1\n\n[node \"pair\"]\n\n[node \"pair.a\"]\nrecipe = "
      "notes\n\n[node \"pair.b\"]\nrecipe = notes\n\n[connection \"link\"]\nfrom = "
      "pair.a.out\nto = pair.b.in\n");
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
  // then what each folder shown, from the sandbox's top, holds after it.
  std::string ran(Line line,
                  std::vector<std::string> words,
                  std::vector<std::string_view> shown,
                  Rows &rows) {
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
    said = std::format("sent {}; {}", show(commands.sent, rows.names()), said);
    for (const std::string_view folder : shown)
      said += std::format("; {} holds {}", folder, tree_of(place / folder));
    return here(said, place);
  }
  std::string
  ran(Line line, std::vector<std::string> words, std::string_view shown, Rows &rows) {
    return ran(line, std::move(words), std::vector{shown}, rows);
  }
  // A frame of the part as a view loads: what its check of the project's drops logged.
  std::string cooked(Rows &rows) {
    node.cook.file_port = &files;
    node.cook.views.insert_or_assign("", project);
    node.cook.said.clear();
    node.cooked();
    return here(show(node.cook.said, rows.names()), place);
  }
};

} // namespace

void cases(Bench &bench) {
  // A node made a recipe, then made again from the drop it became: the files the node no
  // longer holds go, and what no node lists stays, a hidden file, an editor's backup and
  // auto-save; a recipe whose manifest no longer loads is written again (F-184).
  bench.check("Library.cpp/Library::make_part", [](Rows &rows) {
    Framed frame(rows);
    rows.row("1 zz-r, no name -> " + frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    const std::filesystem::path made_at = frame.recipes / "custom" / "zz-r";
    Files::save(made_at / ".keep", "kept\n");
    Files::save(made_at / "one.txt~", "a backup\n");
    Files::save(made_at / "#one.txt#", "unsaved\n");
    Files::save(made_at / "stray.txt", "listed\n");
    Files::remove(frame.place / "projects" / "p" / "zz-r" / "two.txt");
    rows.row(
        "2 made again, two.txt gone from the node, beside it a hidden file, a backup, "
        "an auto-save and stray.txt, which the node never held -> " +
        frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    Files::save(made_at / "view.vlp", "[node \"other\"]\n");
    rows.row("3 made again, its view.vlp naming another node -> " +
             frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    plant_probe(frame.recipes);
    const std::filesystem::path project = frame.place / "projects" / "p";
    Files::save(project / "contracts" / "sample.h", "// the view's sample\n");
    Files::save(project / "zz-r" / "one.txt", "#include \"contracts/sample.h\"\n");
    rows.row("4 made again, one.txt including contracts/sample.h, the library holding "
             "contracts/Sample.h -> " +
             frame.ran(made, {"zz-r"}, "recipes/custom", rows));
  });

  // Where a recipe made goes: never into a folder that holds files and no recipe, a
  // person's own or vulpen's shared code (F-184); a name a recipe has, only for a drop of
  // it, in the group the line names, a bare name taking the one group holding it and
  // refused for two (F-193) or for vulpen's library, which only vulpen/<name> saves over.
  bench.check("Library.cpp/Library::target_of", [](Rows &rows) {
    Framed frame(rows);
    Files::save(frame.recipes / "custom" / "docs" / "notes.md", "a person's notes\n");
    rows.row("01 docs, custom/docs a person's folder holding no recipe -> " +
             frame.ran(made, {"docs"}, "recipes/custom", rows));
    for (const std::string_view word : {"vulpen/shared", "vulpen/library/parts/shared"})
      rows.row(std::format("02 zz-r {} -> {}",
                           word,
                           frame.ran(made,
                                     {"zz-r", std::string(word)},
                                     "recipes/vulpen/library/parts/shared",
                                     rows)));
    rows.row("03 zz-r contracts -> " +
             frame.ran(made, {"zz-r", "contracts"}, "recipes/custom", rows));
    rows.row("04 zz-r mine/zz-r, a group not there yet -> " +
             frame.ran(made, {"zz-r", "mine/zz-r"}, "recipes/mine", rows));
    rows.row("05 zz-r custom/zz-r, only mine holding zz-r -> " +
             frame.ran(made, {"zz-r", "custom/zz-r"}, "recipes/custom", rows));
    rows.row("06 zz-r, no name, only mine holding zz-r -> " +
             frame.ran(made, {"zz-r"}, "recipes/mine", rows));
    Files::copy(frame.recipes / "mine" / "zz-r", frame.recipes / "custom" / "zz-r");
    Files::save(frame.recipes / "custom" / "zz-r" / "notes.md", "custom's own\n");
    rows.row("07 zz-r mine/zz-r, custom holding zz-r too -> " +
             frame.ran(made, {"zz-r", "mine/zz-r"}, "recipes/custom", rows));
    rows.row("08 zz-r, no name, custom and mine holding zz-r -> " +
             frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    rows.row("09 docs zz-r, docs no drop of zz-r -> " +
             frame.ran(made, {"docs", "zz-r"}, "recipes/custom", rows));
    rows.row(
        "10 notes notes, a changed drop of vulpen's notes -> " +
        frame.ran(made, {"notes", "notes"}, "recipes/vulpen/library/parts/notes", rows));
    rows.row("11 notes, no name, that drop -> " +
             frame.ran(made, {"notes"}, "recipes/custom", rows));
    apply(frame.project, "node set notes recipe=notes@00000000");
    rows.row(
        "12 notes vulpen/notes, that drop again -> " +
        frame.ran(
            made, {"notes", "vulpen/notes"}, "recipes/vulpen/library/parts/notes", rows));
    rows.row("13 zz-r Contracts -> " +
             frame.ran(made, {"zz-r", "Contracts"}, "recipes/custom", rows));
    rows.row("14 zz-r Mine/zz-r3, mine holding recipes -> " +
             frame.ran(made, {"zz-r", "Mine/zz-r3"}, "recipes/Mine", rows));
    rows.row("15 zz-r custom/ZZ-R, custom and mine holding zz-r -> " +
             frame.ran(made, {"zz-r", "custom/ZZ-R"}, "recipes/custom", rows));
    // The library part's own name, which the engine reads in no group but vulpen's
    // (F-197): taken there, so no group gets a recipe of it.
    for (const std::string_view word : {"library", "custom/library", "mine/library"})
      rows.row(std::format(
          "16 docs {} -> {}",
          word,
          frame.ran(made, {"docs", std::string(word)}, "recipes/custom", rows)));
    // A name named over a person's folder or file is refused naming the way on; with no
    // name, one numbers past them (F-198, F-199).
    Files::save(frame.recipes / "custom" / "readme", "a person's file\n");
    rows.row("17 docs custom/docs, a person's folder -> " +
             frame.ran(made, {"docs", "custom/docs"}, "recipes/custom", rows));
    rows.row("18 docs custom/readme, a person's file -> " +
             frame.ran(made, {"docs", "custom/readme"}, "recipes/custom", rows));
    Files::save(frame.recipes / "custom" / "Readme2" / "notes.md", "a person's notes\n");
    apply(frame.project, "node add readme");
    Files::save(frame.place / "projects" / "p" / "readme" / "one.txt", "one\n");
    Manifest::refresh(frame.project);
    rows.row("19 readme, no name, custom/readme a file and custom/Readme2 a folder -> " +
             frame.ran(made, {"readme"}, "recipes/custom", rows));
    // Two holders of a name are named by their folders, both where a line names a group
    // holding neither, as the node may be a drop of either (F-203), and vulpen's library
    // holding a name in both kinds by hand (F-201).
    rows.row("20 zz-r other/zz-r, custom and mine holding zz-r -> " +
             frame.ran(made, {"zz-r", "other/zz-r"}, "recipes/custom", rows));
    const std::filesystem::path library = frame.recipes / "vulpen" / "library";
    for (const std::string_view kind : {"parts", "components"})
      Files::save(library / kind / "twin" / "view.vlp",
                  "[manifest]\nversion = 1\n\n[node \"twin\"]\n");
    apply(frame.project, "node set docs recipe=twin@00000000");
    const std::vector<std::string_view> twins{"recipes/vulpen/library/parts/twin",
                                              "recipes/vulpen/library/components/twin"};
    rows.row("21 docs twin, vulpen's parts and components holding twin -> " +
             frame.ran(made, {"docs", "twin"}, twins, rows));
    rows.row("22 docs vulpen/twin, docs a part -> " +
             frame.ran(made, {"docs", "vulpen/twin"}, twins, rows));
  });

  // A recipe made again stays the kind it was made: a part made again as a component,
  // its files gone from the node and a use dropped inside it, and a component made again
  // as a part, its uses gone and a file given it (F-196).
  bench.check("Library.cpp/Library::make", [](Rows &rows) {
    Framed frame(rows);
    plant_pair(frame.recipes);
    const std::filesystem::path project = frame.place / "projects" / "p";
    rows.row("1 zz-r, no name -> " + frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    Files::remove(project / "zz-r" / "one.txt");
    Files::remove(project / "zz-r" / "two.txt");
    Manifest::refresh(frame.project);
    rows.row("2 recipe drop notes zz-r.n -> " +
             frame.ran(dropped, {"notes", "zz-r.n"}, "projects/p/zz-r", rows));
    rows.row("3 zz-r made again, a component now -> " +
             frame.ran(made, {"zz-r"}, "recipes/custom", rows));
    rows.row("4 pair -> " + frame.ran(dropped, {"pair"}, "projects/p/pair", rows));
    apply(frame.project, "node remove keep pair.a");
    apply(frame.project, "node remove keep pair.b");
    for (const std::string_view inner : {"a", "b"})
      Files::remove(project / "pair" / inner / "notes.txt");
    Files::save(project / "pair" / "own.txt", "its own\n");
    Manifest::refresh(frame.project);
    rows.row(
        "5 pair vulpen/pair, its uses gone and a file given it -> " +
        frame.ran(
            made, {"pair", "vulpen/pair"}, "recipes/vulpen/library/components", rows));
    // A part of vulpen's library may hold nodes, as files and stand-ins do: its folder
    // says its kind, not their count, its manifest read or not, and make, saving a part's
    // own node alone, refuses it rather than write a component's manifest beside its
    // files, here a copy shaped as one, its own node no files and its nodes drops
    // (F-364).
    const std::filesystem::path stand =
        frame.recipes / "vulpen" / "library" / "parts" / "stand";
    const std::string held =
        "[manifest]\nversion = 1\n\n[node \"stand\"]\n\n[node \"stand.a\"]\nrecipe = "
        "notes\n\n[node \"stand.b\"]\nrecipe = notes\n";
    Files::save(stand / "view.vlp", held);
    Files::save(stand / "a" / "stand.txt", "its own\n");
    const std::string_view shown_stand = "recipes/vulpen/library/parts/stand";
    rows.row("6 stand -> " + frame.ran(dropped, {"stand"}, "projects/p/stand", rows));
    rows.row("7 stand vulpen/stand, a part of vulpen's holding nodes -> " +
             frame.ran(made, {"stand", "vulpen/stand"}, shown_stand, rows));
    Files::save(stand / "view.vlp", "[manifest\n");
    rows.row("8 stand vulpen/stand, its manifest not reading -> " +
             frame.ran(made, {"stand", "vulpen/stand"}, shown_stand, rows));
    Files::remove(stand / "view.vlp");
    rows.row("9 stand vulpen/stand, its manifest gone -> " +
             frame.ran(made, {"stand", "vulpen/stand"}, shown_stand, rows));
    Files::save(stand / "view.vlp", held);
    apply(frame.project, "node remove keep stand.a");
    apply(frame.project, "node remove keep stand.b");
    Manifest::refresh(frame.project);
    rows.row("10 stand vulpen/stand, its own node alone -> " +
             frame.ran(made, {"stand", "vulpen/stand"}, shown_stand, rows));
    // A group's part may hold nodes too, one naming no recipe, as RV06 lets a part: its
    // manifest says so, not the count of them.
    const std::filesystem::path glow = frame.recipes / "custom" / "glowkit";
    Files::save(glow / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"glowkit\"]\n\n[node "
                "\"glowkit.blur\"]\n");
    Files::save(glow / "blur" / "blur.txt", "a blur\n");
    rows.row("11 custom/glowkit g -> " +
             frame.ran(dropped, {"custom/glowkit", "g"}, "projects/p/g", rows));
    apply(frame.project, "node remove keep g.blur");
    Manifest::refresh(frame.project);
    rows.row("12 g glowkit, g.blur gone -> " +
             frame.ran(made, {"g", "glowkit"}, "recipes/custom/glowkit", rows));
    // Make cannot count the nodes of a library part whose manifest does not read, which
    // a save of one node would cut down; and a recipe's own node is the one named as it,
    // wherever its manifest lists it, as the engine finds it.
    Files::save(stand / "view.vlp", "[manifest\n");
    rows.row("13 stand vulpen/stand, its own node alone, its manifest not reading -> " +
             frame.ran(made, {"stand", "vulpen/stand"}, shown_stand, rows));
    Files::save(frame.recipes / "custom" / "glow" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"glow.a\"]\nrecipe = notes\n\n[node "
                "\"glow\"]\n");
    rows.row("14 custom/glow gl, glow's own node listed last -> " +
             frame.ran(dropped, {"custom/glow", "gl"}, "projects/p/gl", rows));
    rows.row("15 gl glow -> " +
             frame.ran(made, {"gl", "glow"}, "recipes/custom/glow", rows));
    // A folder of vulpen's library for one job, as postfx/, holds parts and components
    // side by side (RV06): a drop of either is saved again where it is, as the kind its
    // manifest says, one that does not read is refused as a kind's is, and a path names a
    // new one there, but never in contracts/, which holds no recipe.
    const std::filesystem::path postfx = frame.recipes / "vulpen" / "library" / "postfx";
    Files::save(postfx / "haze" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"haze\"]\n");
    Files::save(postfx / "haze" / "haze.txt", "a haze\n");
    Files::save(postfx / "mist" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"mist\"]\n\n[node "
                "\"mist.a\"]\nrecipe = haze\n");
    const std::string_view effects = "recipes/vulpen/library/postfx";
    rows.row("16 haze -> " + frame.ran(dropped, {"haze"}, "projects/p/haze", rows));
    rows.row("17 mist -> " + frame.ran(dropped, {"mist"}, "projects/p/mist", rows));
    rows.row("18 haze vulpen/haze, a part in postfx/ -> " +
             frame.ran(made, {"haze", "vulpen/haze"}, effects, rows));
    rows.row("19 mist vulpen/library/postfx/mist, a component there -> " +
             frame.ran(made, {"mist", "vulpen/library/postfx/mist"}, effects, rows));
    rows.row("20 haze vulpen/mist, a drop of another -> " +
             frame.ran(made, {"haze", "vulpen/mist"}, effects, rows));
    rows.row("21 zz-r vulpen/library/postfx/fog, a new one -> " +
             frame.ran(made, {"zz-r", "vulpen/library/postfx/fog"}, effects, rows));
    rows.row("22 haze vulpen/library/contracts/haze -> " +
             frame.ran(made, {"haze", "vulpen/library/contracts/haze"}, effects, rows));
    Files::save(postfx / "haze" / "view.vlp", "[manifest\n");
    rows.row("23 haze vulpen/haze, its manifest not reading -> " +
             frame.ran(made, {"haze", "vulpen/haze"}, effects, rows));
    Files::save(postfx / "haze" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"haze\"]\n");
    // A recipe that moved leaves its old folder where git ignores a file in it: no
    // recipe, so a drop is saved again where the manifest is, and list names it once.
    Files::save(frame.recipes / "vulpen" / "library" / "parts" / "mist" / "state.log",
                "");
    rows.row("24 mist vulpen/mist, a folder of its name left in parts/ -> " +
             frame.ran(made, {"mist", "vulpen/mist"}, effects, rows));
    rows.row("25 list vulpen, with that folder -> " +
             frame.ran(listed, {"vulpen"}, effects, rows));
    // What a person wrote over the node goes along, to the top of a new recipe, and so
    // does its log word; a comment a blank line parts from it is another's. Made again
    // under another name, a drop leaves the recipe it came from as it was, and the
    // answer says so.
    Files::save(frame.project.file,
                "# the project's own\n[manifest]\nversion = 1\n\n# of none\n\n"
                "# Says hello.\n# Twice.\n[node \"zz-r\"]\nlog = info\n");
    apply(frame.project, "node set zz-r recipe= log=info");
    const std::string_view custom = "recipes/custom/said";
    rows.row("26 zz-r said, a comment over it and log = info -> " +
             frame.ran(made, {"zz-r", "said"}, custom, rows));
    rows.row("27 zz-r said, made again -> " +
             frame.ran(made, {"zz-r", "said"}, custom, rows));
    rows.row("28 zz-r other, a drop of said -> " +
             frame.ran(made, {"zz-r", "other"}, "recipes/custom/other", rows));
  });

  // A drop's edits are known before a file is written, so one that cannot be sent leaves
  // the view as it was; but a drop named as the view's shared code, or a recipe naming
  // a contract nowhere to read, writes its files first (F-187).
  bench.check("Library.cpp/Library::drop", [](Rows &rows) {
    Framed frame(rows);
    rows.row("1 notes, no name, the view holding a node notes -> " +
             frame.ran(dropped, {"notes"}, "projects/p", rows));
    for (const std::string_view name : {"shared", "contracts"})
      rows.row(std::format(
          "2 notes {}, no such folder in the view -> {}",
          name,
          frame.ran(dropped, {"notes", std::string(name)}, "projects/p", rows)));
    Files::save(frame.recipes / "custom" / "inc" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"inc\"]\n");
    Files::save(frame.recipes / "custom" / "inc" / "Inc.cpp",
                "// once #include \"contracts/Gone.h\"\n");
    rows.row("3 custom/inc, whose C++ names contracts/Gone.h in a comment -> " +
             frame.ran(dropped, {"custom/inc"}, "projects/p", rows));
    frame.project.children.push_back(
        Child{.name = "kid", .file = frame.place / "projects" / "kid" / "view.vlp"});
    rows.row("4 notes kid, the view hosting a view kid from another folder -> " +
             frame.ran(dropped, {"notes", "kid"}, "projects/p", rows));
    rows.row("5 notes Shared -> " +
             frame.ran(dropped, {"notes", "Shared"}, "projects/p", rows));
    plant_probe(frame.recipes);
    Files::save(frame.place / "projects" / "p" / "contracts" / "sample.glsl",
                "// the view's sample\n");
    rows.row("6 probe, its shader including contracts/Sample.glsl, the view holding "
             "contracts/sample.glsl -> " +
             frame.ran(dropped, {"probe"}, "projects/p/contracts", rows));
  });

  // A sync brings a drop up to its recipe while the copy is as it was, so the view's own
  // change is never lost; but a count port is no part of a fingerprint, so a person's
  // change of it reads as none, and a sync after the recipe changed puts the recipe's
  // back (F-185). The fix moves these rows.
  bench.check("Library.cpp/Library::sync", [](Rows &rows) {
    Framed frame(rows);
    const std::filesystem::path probe = plant_probe(frame.recipes);
    rows.row("1 probe, counting its invocations by its port rays -> " +
             frame.ran(dropped, {"probe"}, "projects/p/probe", rows));
    rows.row("2 sync probe, nothing changed -> " +
             frame.ran(synced, {"probe"}, "projects/p/probe", rows));
    apply(frame.project, "node set probe invocations=pixels");
    rows.row("3 invocations=pixels set in the view, the load's check -> " +
             frame.cooked(rows));
    Files::save(probe / "probe.comp", "#include \"contracts/Sample.glsl\"\n// two\n");
    rows.row("4 sync probe, the recipe's shader changed since -> " +
             frame.ran(synced, {"probe"}, "projects/p/probe", rows));
  });

  // A file a person put beside a drop's code for a param of it is theirs: the load's
  // check says nothing of it and a sync leaves it, and so is one that is no code before a
  // param names it; code beside the recipe's is a change.
  bench.check("Copies.h/as_dropped", [](Rows &rows) {
    Framed frame(rows);
    const std::filesystem::path probe = plant_probe(frame.recipes);
    Files::save(probe / "Probe.cpp", "  _file = node.sets(\"file\") ? 1 : 0;\n");
    const std::filesystem::path mine = frame.place / "projects" / "p" / "probe";
    rows.row("1 probe -> " + frame.ran(dropped, {"probe"}, "projects/p/probe", rows));
    Files::save(mine / "cat.png", "a cat");
    rows.row("2 cat.png beside it, no param naming it, sync probe -> " +
             frame.ran(synced, {"probe"}, "projects/p/probe", rows));
    apply(frame.project, "node set probe param=file=dog.png,./cat.png");
    rows.row("3 its param file naming it, the load's check -> " + frame.cooked(rows));
    Files::save(probe / "probe.comp", "// two\n");
    rows.row("4 sync probe, the recipe's shader changed since -> " +
             frame.ran(synced, {"probe"}, "projects/p/probe", rows));
    Files::save(mine / "Probe.cpp", "// mine\n");
    rows.row("5 its C++ changed too, sync probe -> " +
             frame.ran(synced, {"probe"}, "projects/p/probe", rows));
  });

  // A sync keeps each param the view set that the recipe's code reads, its manifest
  // naming it or not, as picture's file, which no manifest can give (F-431); one its
  // code names no longer, or in a comment alone, goes, and the answer says so.
  bench.check("Copies.h/kept_params", [](Rows &rows) {
    Framed frame(rows);
    const std::filesystem::path probe = plant_probe(frame.recipes);
    rows.row("1 probe -> " + frame.ran(dropped, {"probe"}, "projects/p/contracts", rows));
    apply(frame.project,
          "node set probe param=file=a.png param=tint=1 param=gone=2 param=speed=3");
    Files::save(probe / "Probe.cpp",
                "  _file = node.sets(\"file\") ? 1 : 0;\n  // node.sets(\"speed\");\n");
    Files::save(probe / "probe.comp", "  float tint;\n  // float gone;\n");
    rows.row("2 file, tint, gone and speed set in the view, then sync probe, whose C++ "
             "reads file and whose shader reads tint -> " +
             frame.ran(synced, {"probe"}, "projects/p/contracts", rows));
  });

  // What a drop or sync writes: the nodes' files, and each contract and shared file they
  // include that the view lacks; one the view has stays (V03), and a drop, a sync and
  // the load's check name each that differs from the recipe's, as a fingerprint holds
  // nodes' files alone (F-189); all read before any is saved (F-187).
  bench.check("Library.cpp/Library::write", [](Rows &rows) {
    Framed frame(rows);
    const std::filesystem::path probe = plant_probe(frame.recipes);
    const std::filesystem::path contracts =
        frame.recipes / "vulpen" / "library" / "contracts";
    const std::vector<std::string_view> shown{
        "projects/p/probe", "projects/p/contracts", "projects/p/shared"};
    rows.row(
        "1 probe, its C++ and shader including a contract and its C++ shared code -> " +
        frame.ran(dropped, {"probe"}, shown, rows));
    Files::save(contracts / "Sample.h", "// sample two\n");
    Files::save(contracts / "Sample.glsl", "// sample two\n");
    rows.row("2 sync probe, the library's contract Sample changed since -> " +
             frame.ran(synced, {"probe"}, shown, rows));
    Files::save(probe / "probe.comp", "#include \"contracts/Sample.glsl\"\n// two\n");
    rows.row("3 sync probe, the recipe's shader changed since -> " +
             frame.ran(synced, {"probe"}, shown, rows));
    rows.row("4 the load's check -> " + frame.cooked(rows));
    rows.row("5 probe, no name, again -> " +
             frame.ran(dropped, {"probe"}, "projects/p/probe2", rows));
    Files::save(probe / "probe.comp", "#include \"contracts/Gone.glsl\"\n// three\n");
    rows.row("6 sync probe, the recipe's shader now including a contract nowhere -> " +
             frame.ran(synced, {"probe"}, shown, rows));
  });

  // A component is made of the recipes the nodes inside it were dropped from; but a drop
  // of one names no recipe on the nodes inside it, so a dropped component is never made
  // again, and the load's warning for a changed one names that refused line (F-186). The
  // fix moves these rows. A connection is written bare, as a use names it (F-363).
  bench.check("Library.cpp/Library::make_component", [](Rows &rows) {
    Framed frame(rows);
    plant_pair(frame.recipes);
    const std::vector<std::string_view> shown{"projects/p/pair", "recipes/custom"};
    rows.row("1 pair, two uses of notes and a connection -> " +
             frame.ran(dropped, {"pair"}, shown, rows));
    rows.row("2 recipe make pair -> " + frame.ran(made, {"pair"}, shown, rows));
    Files::save(frame.place / "projects" / "p" / "pair" / "a" / "notes.txt", "mine\n");
    rows.row("3 pair.a's notes.txt changed in the view, the load's check -> " +
             frame.cooked(rows));
    // A component made again using a drop of itself, or of one using it, would never
    // load again, its old manifest gone (F-195).
    Files::save(frame.place / "projects" / "p" / "pair" / "a" / "notes.txt",
                "the library's\n");
    const std::string dropped_c = frame.ran(dropped, {"pair2", "pair.c"}, shown, rows);
    rows.row("4 recipe drop pair2 pair.c, then pair made again -> " + dropped_c + " -> " +
             frame.ran(made, {"pair", "pair2"}, shown, rows));
    Files::save(frame.recipes / "custom" / "outer" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"outer\"]\n\n[node "
                "\"outer.in\"]\nrecipe = pair2\n");
    apply(frame.project, "node remove keep pair.c");
    for (const std::string_view inner : {"a", "b"})
      Files::remove(frame.place / "projects" / "p" / "pair" / "c" / inner / "notes.txt");
    Manifest::refresh(frame.project);
    const std::string dropped_d = frame.ran(dropped, {"outer", "pair.d"}, shown, rows);
    rows.row("5 recipe drop outer pair.d, outer using pair2, then pair made again -> " +
             dropped_d + " -> " + frame.ran(made, {"pair", "pair2"}, shown, rows));
    // A component make wrote before names its connection with its own name in front: a
    // use names it as the bare one, so a drop of one using it prints and runs alike, and
    // the load reads it as no change (F-363).
    Files::save(
        frame.recipes / "custom" / "pair2" / "view.vlp",
        "[manifest]\nversion = 1\n\n[node \"pair2\"]\n\n[node \"pair2.a\"]\nrecipe = "
        "notes\n\n[node \"pair2.b\"]\nrecipe = notes\n\n[connection "
        "\"pair2.link\"]\nfrom = pair2.a.out\nto   = pair2.b.in\n");
    rows.row("6 pair2 naming pair2.link, recipe drop outer pair.e -> " +
             frame.ran(dropped, {"outer", "pair.e"}, "projects/p/pair/e", rows) +
             " -> the load's check -> " + frame.cooked(rows));
    // A connection named as the node it is in, as connect names one after its writer's
    // port, or as the recipe made of it, which a reading would strip, keeps the recipe's
    // name in front, so the recipe loads and prints as the node it was made of.
    const std::vector<std::string_view> made_shown{"recipes/custom/link",
                                                   "recipes/custom/twin"};
    const std::string dropped_link =
        frame.ran(dropped, {"pair", "link"}, made_shown, rows);
    const std::string made_link = frame.ran(made, {"link", "link"}, made_shown, rows);
    rows.row("7 pair dropped as link, recipe make link link -> " + dropped_link + " -> " +
             made_link + " -> the load's check -> " + frame.cooked(rows));
    frame.ran(dropped, {"pair", "twin"}, made_shown, rows);
    apply(frame.project, "disconnect twin.link");
    apply(frame.project, "connect twin twin.a.out twin.b.in");
    const std::string made_twin = frame.ran(made, {"twin", "twin"}, made_shown, rows);
    rows.row(
        "8 pair dropped as twin, its connection named twin, recipe make twin twin -> " +
        made_twin + " -> the load's check -> " + frame.cooked(rows));
    // A connection named as a use inside the node, as connect names one after its
    // writer's port where a use bears that name too, is the node's own and is kept: only
    // one whose ends all lie in that use came with the use's recipe.
    const std::vector<std::string_view> named_shown{"recipes/custom/nine"};
    frame.ran(dropped, {"pair", "nine"}, named_shown, rows);
    apply(frame.project, "disconnect nine.link");
    apply(frame.project, "connect a nine.a.out nine.b.in");
    const std::string made_nine = frame.ran(made, {"nine", "nine"}, named_shown, rows);
    rows.row("9 pair dropped as nine, its connection named a as the use nine.a, recipe "
             "make nine nine -> " +
             made_nine + " -> the load's check -> " + frame.cooked(rows));
  });

  // A copy of a view's node by its folder keeps each use's recorded print inside it, as
  // its own node keeps its recipe's: a change made inside a use since its drop reads as
  // one in the copy too, and its sync is refused rather than overwrite it (F-365).
  bench.check("Library.cpp/Library::recipe_word", [](Rows &rows) {
    Framed frame(rows);
    plant_pair(frame.recipes);
    const std::filesystem::path pair = frame.place / "projects" / "p" / "pair";
    const std::vector<std::string_view> shown{"projects/p/pair2"};
    rows.row("1 pair -> " + frame.ran(dropped, {"pair"}, "projects/p/pair", rows));
    Files::save(pair / "a" / "notes.txt", "mine\n");
    Manifest::refresh(frame.project);
    rows.row("2 pair.a's notes.txt changed, then recipe drop <pair's folder> pair2 -> " +
             frame.ran(dropped, {pair.string() + "/", "pair2"}, shown, rows));
    rows.row("3 the load's check -> " + frame.cooked(rows));
    rows.row("4 sync pair2.a -> " + frame.ran(synced, {"pair2.a"}, shown, rows));
  });

  // A path in a view that leads to no node: a folder not there named whole, as the path
  // was counted, and one there that the manifest names no node for by its manifest.
  bench.check("Library.cpp/Library::source_of, a path to no node", [](Rows &rows) {
    Framed frame(rows);
    const std::filesystem::path project = frame.place / "projects" / "p";
    rows.row(
        "1 recipe drop <p's folder>/gone/far, not there -> " +
        frame.ran(dropped, {(project / "gone" / "far").string()}, "projects/p", rows));
    Files::save(project / "loose" / "one.txt", "one\n");
    rows.row("2 recipe drop <p's folder>/loose, a folder of no node -> " +
             frame.ran(dropped, {(project / "loose").string()}, "projects/p", rows));
  });

  // A node inside a recipe that used another holds code of its own from the recipe's
  // next version: a sync takes the word it had away, as the load would check it against
  // a recipe it is no copy of.
  bench.check("Library.cpp/Library::edits, a node inside leaves its recipe",
              [](Rows &rows) {
                Framed frame(rows);
                plant_pair(frame.recipes);
                frame.ran(dropped, {"pair"}, "projects/p/pair", rows);
                Files::save(frame.recipes / "vulpen" / "library" / "components" / "pair" /
                                "view.vlp",
                            "[manifest]\nversion = 1\n\n[node \"pair\"]\n\n[node "
                            "\"pair.a\"]\nrecipe = notes\n\n[node \"pair.b\"]\n\n"
                            "[connection \"link\"]\nfrom = pair.a.out\nto = "
                            "pair.b.in\n");
                rows.row("sync pair, whose b uses notes no more -> " +
                         frame.ran(synced, {"pair"}, "projects/p/pair", rows));
              });

  // A drop's own connections are what it copied; but one an outside reader joined is
  // taken out of the copy, so the load warns the drop changed and a sync refuses, though
  // nothing inside it did (F-190). The fix moves these rows.
  bench.check("Copies.h/copy_of", [](Rows &rows) {
    Framed frame(rows);
    plant_pair(frame.recipes);
    rows.row("1 pair -> " + frame.ran(dropped, {"pair"}, "projects/p/pair", rows));
    apply(frame.project, "connect pair.link pair.a.out docs.in");
    rows.row("2 docs.in joined to pair's own connection link, the load's check -> " +
             frame.cooked(rows));
    rows.row("3 sync pair -> " + frame.ran(synced, {"pair"}, "projects/p/pair", rows));
    const std::filesystem::path pair =
        frame.recipes / "vulpen" / "library" / "components" / "pair" / "view.vlp";
    Files::save(
        pair,
        "[manifest]\nversion = 1\n\n[node \"pair\"]\n\n[node \"pair.a\"]\nrecipe = "
        "notes\n\n[node \"pair.b\"]\nrecipe = notes\n\n[node \"pair.c\"]\nrecipe = "
        "notes\n\n[connection \"link\"]\nfrom = pair.a.out\nto = pair.b.in\n");
    rows.row("4 sync pair, the recipe given a node c since -> " +
             frame.ran(synced, {"pair"}, "projects/p/pair", rows));
    Files::save(
        pair,
        "[manifest]\nversion = 1\n\n[node \"pair\"]\n\n[node \"pair.a\"]\nrecipe = "
        "notes\n\n[node \"pair.b\"]\nrecipe = notes\n\n[node \"pair.c\"]\nrecipe = "
        "notes\n");
    rows.row("5 sync pair, the recipe's connection link gone since -> " +
             frame.ran(synced, {"pair"}, "projects/p/pair", rows));
  });
}

} // namespace VP::bench
