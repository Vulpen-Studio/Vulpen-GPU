#include "files/Files.cpp"

#include "runtime/Edits.h"
#include "runtime/Text.h"
#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The library's ide/files: new, rename, copy and remove over a project in the sandbox,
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
  return planted(
      rows,
      {"recipes/vulpen/library/parts/files/view.vlp=[manifest]\nversion = 1\n",
       "projects/p/view.vlp=[manifest]\nversion = 1\n\n[node \"spin\"]\n",
       "projects/p/spin/spin.comp=// spin\n",
       "outside/canary.txt=keep me\n",
       "outside/deep/two.txt=keep me too\n",
       "old/canary.txt=old, and kept\n",
       "projects/my p/view.vlp=[manifest]\nversion = 1\n\n[node \"spin\"]\n",
       "projects/my p/spin/spin.vert=// spin\n",
       "recipes/vulpen/library/parts/files/start/Name.vert.in=// Name of <node>\n",
       "recipes/vulpen/library/parts/files/start/Name.tesc.in=// Name of <node>\n",
       "recipes/vulpen/library/parts/files/start/Name.tese.in=// Name of <node>\n",
       "recipes/vulpen/library/parts/files/start/Name.geom.in=// Name of <node>\n",
       "recipes/vulpen/library/parts/files/start/Name.frag.in=// Name of <node>\n",
       "recipes/vulpen/library/parts/files/start/Name.comp.in=// Name of <node>\n",
       "recipes/vulpen/library/parts/files/start/Name.cpp.in=// Name of <node>\n",
       "recipes/vulpen/library/parts/files/start/Name.h.in=// Name of <node>\n"});
}

// A remove's folder in a trash, by the time it went, with the number a second remove in
// the same second takes, which a run may or may not meet, as <stamp>, which each run
// moves.
std::string unstamped(std::string text) {
  constexpr std::string_view shape = "00000000T000000Z";
  for (std::size_t at = 0; at + shape.size() <= text.size(); ++at) {
    bool stamp = true;
    for (std::size_t in = 0; in < shape.size() && stamp; ++in)
      stamp = shape[in] == '0'
                  ? std::isdigit(static_cast<unsigned char>(text[at + in])) != 0
                  : text[at + in] == shape[in];
    if (!stamp)
      continue;
    std::size_t end = at + shape.size();
    if (end + 1 < text.size() && text[end] == '-' &&
        std::isdigit(static_cast<unsigned char>(text[end + 1])) != 0)
      for (++end;
           end < text.size() && std::isdigit(static_cast<unsigned char>(text[end]));)
        ++end;
    text.replace(at, end - at, "<stamp>");
  }
  return text;
}

// A line the part sends a view, as "p: node add spin", run on that view as the engine's
// edits run it (Edits.cpp), so the next line reads the view it left: a node added or
// set, word by word through Edits::word, removed with the nodes inside it and each end
// there, or moved before another; a connection made or dropped. Refused, it throws, and
// the command that sent it fails, as a refusal fails a command. Any other line, as new's
// own, runs nothing here.
void apply(View &view, std::string_view line) {
  const std::string prefix = view.name + ": ";
  if (!line.starts_with(prefix))
    return;
  line.remove_prefix(prefix.size());
  const std::vector<std::string_view> word = VP::words_in(line);
  const auto words = std::span(word);
  const auto key_and_value = [](std::string_view given) {
    const std::size_t equals = given.find('=');
    if (equals == std::string_view::npos)
      throw std::runtime_error(std::format("{} is not word=value", given));
    return std::pair{given.substr(0, equals), given.substr(equals + 1)};
  };
  const auto inside = [&](std::string_view name, std::string_view node) {
    return VP::within(name, node);
  };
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
    for (const std::string_view given : words.subspan(3))
      if (const auto [key, value] = key_and_value(given); !value.empty())
        Edits::word(*node, key, value);
  } else if (word.size() == 4 && word[0] == "node" && word[1] == "remove") {
    if (std::ranges::find(view.nodes, word[3], &Node::name) == view.nodes.end())
      throw std::runtime_error(std::format("no node is named {}", word[3]));
    for (Connection &each : view.connections)
      std::erase_if(each.to,
                    [&](const Endpoint &end) { return inside(end.node, word[3]); });
    std::erase_if(view.connections, [&](const Connection &each) {
      return inside(each.from.node, word[3]) || each.to.empty();
    });
    std::erase_if(view.nodes,
                  [&](const Node &each) { return inside(each.name, word[3]); });
  } else if (word.size() == 4 && word[0] == "node" && word[1] == "move") {
    const auto moving = std::ranges::stable_partition(
        view.nodes, [&](const Node &node) { return !inside(node.name, word[2]); });
    std::vector<Node> moved(moving.begin(), moving.end());
    view.nodes.erase(moving.begin(), moving.end());
    view.nodes.insert(
        std::ranges::find(view.nodes, word[3], &Node::name), moved.begin(), moved.end());
  } else if (word.size() >= 4 && word[0] == "connect") {
    Connection made{.name = std::string(word[1]), .from = Edits::endpoint(word[2])};
    for (const std::string_view to : words.subspan(3))
      made.to.push_back(Edits::endpoint(to));
    Edits::connect(view, std::move(made));
  } else if (word.size() == 2 && word[0] == "disconnect") {
    std::erase_if(view.connections,
                  [&](const Connection &each) { return each.name == word[1]; });
  } else {
    throw std::logic_error(std::format("files sends no line {}", line));
  }
}

struct Framed {
  // The part, by its full name: in VP, Files is the platform's.
  Running<::Files> node;
  FakeCommands commands;
  SandboxFiles files;
  std::filesystem::path place;
  std::filesystem::path project;
  // The view vulpen started with, an app's, hosting the project as view p, as the ide
  // hosts a project; each line's edits applied to p, and after a command p written over
  // its manifest and its nodes' files listed again, as a typed line's change is.
  View start;
  View view;
  // Where the lines are typed: the prompt's folder, the project's unless a check moves
  // it.
  std::filesystem::path typed_at;

  explicit Framed(const Rows &rows, std::string_view folder = "p")
      : place(tree(rows)), project(place / "projects" / folder),
        view(Manifest::load(project / "view.vlp")) {
    node.bind.folder_path =
        (place / "recipes" / "vulpen" / "library" / "parts" / "files").string();
    node.bound();
    // The start files bind opened, which it names from the part's folder.
    for (const std::string &file : node.bind.files)
      files.node_files.push_back(
          (std::filesystem::path(node.bind.folder_path) / file).string());
    view.name = "p";
    typed_at = project;
    Manifest::refresh(view);
    start = View{.name = "", .file = place / "start" / "view.vlp"};
    start.children.push_back(Child{.name = "p", .file = project / "view.vlp"});
    commands.answers = [this](std::string_view line) {
      apply(view, line);
      return std::string("set");
    };
  }
  // A line of a command, typed at the project's folder, its paths resolved as the engine
  // gives a command's <file> words: what it sent and answered, or what it refused; then
  // p's nodes, and what each folder shown, from the sandbox's top, holds after it.
  std::string ran(Line line,
                  std::vector<std::string> words,
                  std::vector<std::string_view> shown,
                  Rows &rows) {
    FakeCall call;
    call.running = {static_cast<std::uint32_t>(line)};
    call.words = std::move(words);
    call.addressed = view;
    call.views.insert_or_assign("", start);
    call.views.insert_or_assign("p", view);
    call.from = typed_at;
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
    Manifest::save(view);
    Manifest::refresh(view);
    return seen(std::format("sent {}; {}", show(commands.sent, rows.names()), said),
                shown);
  }
  // A frame of the part, after the lines before it: what each folder shown holds then.
  std::string cooked(std::vector<std::string_view> shown) {
    node.cook.file_port = &files;
    node.cooked();
    return seen("a frame", shown);
  }
  // What was said, then p's nodes and each folder shown; paths from the sandbox's top,
  // and from where vulpen started, which the cwd context moves, read <here>.
  std::string seen(std::string said, const std::vector<std::string_view> &shown) const {
    std::string nodes;
    for (const Node &each : view.nodes)
      nodes.append(nodes.empty() ? "" : ", ").append(each.name);
    said += std::format("; p's nodes [{}]", nodes);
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
// check says so in its one row, which bench.py counts as not run here.
bool linked(const std::filesystem::path &target, const std::filesystem::path &link) {
  std::error_code failed;
  std::filesystem::create_directory_symlink(target, link, failed);
  return !failed;
}

} // namespace

void cases(Bench &bench) {
  // A folder in a project that is a link to a folder elsewhere lists as a folder; a
  // remove takes the link and leaves what it leads to, as the frame that prunes the trash
  // past 30 days and a remove in the trash do, and a copy brings the link, never what it
  // leads to: the canaries outside stay whole. Before, each walked into the link, and the
  // prune and the remove in the trash deleted what it reached, with no line and no undo
  // (F-235).
  bench.check("Files.cpp/Files::remove, a link to a folder", [](Rows &rows) {
    Framed frame(rows);
    const std::filesystem::path old =
        frame.project / ".vulpen" / "trash" / "20261101T000000Z";
    Files::make(old);
    if (!linked(frame.place / "outside", frame.project / "assets") ||
        !linked(frame.place / "old", old / "assets")) {
      rows.row("?? needs a link: none to a folder can be made here");
      return;
    }
    const std::vector<std::string_view> shown{"outside", "old"};
    rows.row("1 remove assets, a link to outside -> " +
             frame.ran(removed, {frame.at("assets")}, shown, rows));
    linked(frame.place / "outside", frame.project / "assets");
    rows.row("2 remove force assets, linked again -> " +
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
    const std::filesystem::path kit = frame.project / "kit";
    Files::save(kit / "kit.comp", "// kit\n");
    if (!linked(frame.place / "outside", kit / "assets"))
      return rows.row("no link to a folder can be made here");
    rows.row("5 copy kit kit2, kit holding a link to outside -> " +
             frame.ran(copied,
                       {frame.at("kit"), frame.at("kit2")},
                       {"outside", "projects/p/kit2"},
                       rows));
  });

  // A node that is a recipe as it stands has no folder to remove, so it goes from the
  // graph, its answer the engine's; a path neither a file nor a node is refused.
  bench.check("Files.cpp/Files::remove", [](Rows &rows) {
    Framed frame(rows);
    frame.view.nodes.push_back(Node{.name = "alone"});
    rows.row("remove alone, a node with no folder -> " +
             frame.ran(removed, {frame.at("alone")}, {}, rows));
    rows.row("remove alone again, gone -> " +
             frame.ran(removed, {frame.at("alone")}, {}, rows));
  });

  // A folder that holds files is refused without force, by a line that offers the forced
  // one: its path counts from where the line was typed, the project's folder or the top
  // above it, as a <file> word does, so the line offered does as it reads there.
  bench.check("Files.cpp/Files::remove", [](Rows &rows) {
    Framed frame(rows);
    Files::save(frame.project / "kit" / "kit.comp", "// kit\n");
    rows.row("remove kit, typed in the project -> " +
             frame.ran(removed, {frame.at("kit")}, {"projects/p/kit"}, rows));
    frame.typed_at = frame.place;
    rows.row("remove projects/p/kit, typed at the top -> " +
             frame.ran(removed, {frame.at("kit")}, {"projects/p/kit"}, rows));
    frame.typed_at = frame.project / "other";
    rows.row("remove ../kit, typed in a folder beside it -> " +
             frame.ran(removed, {frame.at("kit")}, {"projects/p/kit"}, rows));
  });

  // New makes a file from its start and adds the node its folder is; but a line whose
  // folder is named again is refused after the file's save made it (F-238), a folder
  // named as a view the project hosts is written before node add is refused (F-236), and
  // a name taken in another case, one file on Windows and macOS, is not refused, so
  // there new writes over it (F-234). The fixes move these rows.
  bench.check("Files.cpp/Files::make", [](Rows &rows) {
    Framed frame(rows);
    rows.row("1 new glow/glow.comp -> " +
             frame.ran(made, {frame.at("glow/glow.comp")}, {"projects/p/glow"}, rows));
    rows.row(
        "2 new a/b.comp a/ -> " +
        frame.ran(made, {frame.at("a/b.comp"), frame.at("a/")}, {"projects/p/a"}, rows));
    frame.view.children.push_back(
        Child{.name = "kid", .file = frame.place / "projects" / "kid" / "view.vlp"});
    rows.row("3 new kid/x.comp, p hosting a view kid from another folder -> " +
             frame.ran(made, {frame.at("kid/x.comp")}, {"projects/p/kid"}, rows));
    rows.row("4 new spin/Spin.comp beside spin/spin.comp -> " +
             frame.ran(made, {frame.at("spin/Spin.comp")}, {"projects/p/spin"}, rows));
    rows.row("5 new Spin/x.comp beside spin/ -> " +
             frame.ran(made, {frame.at("Spin/x.comp")}, {"projects/p/Spin"}, rows));
    rows.row("6 new c/x.comp C/x.comp, one path named twice in two cases -> " +
             frame.ran(made,
                       {frame.at("c/x.comp"), frame.at("C/x.comp")},
                       {"projects/p/c", "projects/p/C"},
                       rows));
  });

  // A node's folder renamed renames the node; but onto the name of a node with no folder
  // it moves the folder and removes the node, then node add is refused, the node gone
  // (F-241). A name another takes but for case is refused, a copy's too, but for a
  // rename's own (F-234).
  bench.check("Files.cpp/Files::rename_node", [](Rows &rows) {
    Framed frame(rows);
    apply(frame.view, "p: node add ghost");
    rows.row("1 rename spin twirl -> " + frame.ran(renamed,
                                                   {frame.at("spin"), frame.at("twirl")},
                                                   {"projects/p/twirl"},
                                                   rows));
    rows.row("2 rename twirl ghost, ghost a node with no folder -> " +
             frame.ran(renamed,
                       {frame.at("twirl"), frame.at("ghost")},
                       {"projects/p/twirl", "projects/p/ghost"},
                       rows));
    rows.row("3 rename twirl/spin.comp twirl/Spin.comp, a rename by case alone -> " +
             frame.ran(renamed,
                       {frame.at("twirl/spin.comp"), frame.at("twirl/Spin.comp")},
                       {"projects/p/twirl"},
                       rows));
    rows.row("4 copy twirl/Spin.comp twirl/SPIN.comp, one file on Windows and macOS -> " +
             frame.ran(copied,
                       {frame.at("twirl/Spin.comp"), frame.at("twirl/SPIN.comp")},
                       {"projects/p/twirl"},
                       rows));
  });

  // A recipe's folder renamed renames the recipe: its manifest's nodes renamed in its
  // text, its uses kept uses and its comments kept (F-239), and each recipe using it, a
  // component's and an app's,
  // naming it anew, named in the answer (F-240); a manifest using it that does not load
  // refuses the line before anything moves.
  bench.check("Files.cpp/Files::follow_recipe", [](Rows &rows) {
    Framed frame(rows);
    const std::filesystem::path library = frame.place / "recipes" / "vulpen" / "library";
    Files::save(library / "parts" / "tip" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"tip\"]\n");
    Files::save(
        library / "components" / "card" / "view.vlp",
        "# a card, a tip on it\n[manifest]\nversion = 1\n\n# a verse\n[node \"card\"]\n\n"
        "[node \"card.tip\"] # its tip\nrecipe = tip\n\n[node \"card.face\"]\n\n"
        "[connection \"shown\"]\nfrom = card.face.picture\nto   = card.tip.under\n");
    Files::save(library / "components" / "deck" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"deck\"]\n\n[node \"deck.card\"]\n"
                "recipe = card\n");
    Files::save(frame.place / "recipes" / "vulpen" / "app" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"card\"]\nrecipe = card\n");
    const std::vector<std::string_view> shown{"recipes/vulpen/library/components",
                                              "recipes/vulpen/app"};
    rows.row("1 rename components/card components/hand, deck and the app using it -> " +
             frame.ran(renamed,
                       {(library / "components" / "card").string(),
                        (library / "components" / "hand").string()},
                       shown,
                       rows));
    Files::save(frame.place / "recipes" / "custom" / "broken" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"broken\"]\nrecipe = hand\n\nnope\n");
    rows.row("2 rename components/hand components/card, custom/broken using it and not "
             "loading -> " +
             frame.ran(renamed,
                       {(library / "components" / "hand").string(),
                        (library / "components" / "card").string()},
                       shown,
                       rows));
    // A recipe is found by its name alone, vulpen's library's first: a name another
    // recipe holds, as the library part's own, has its users run that one (F-197).
    Files::remove(frame.place / "recipes" / "custom" / "broken" / "view.vlp");
    rows.row("3 rename components/hand components/tip, tip a part of the library -> " +
             frame.ran(renamed,
                       {(library / "components" / "hand").string(),
                        (library / "components" / "tip").string()},
                       shown,
                       rows));
    Files::save(library / "parts" / "library" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"library\"]\n");
    const std::filesystem::path custom = frame.place / "recipes" / "custom";
    Files::save(custom / "mine" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"mine\"]\n");
    rows.row("4 rename custom/mine custom/Library, vulpen's library part library -> " +
             frame.ran(renamed,
                       {(custom / "mine").string(), (custom / "Library").string()},
                       {"recipes/custom"},
                       rows));
    // A group keeps what its recipes share in contracts/ and shared/, no recipe's names;
    // and the engine takes any folder of the library's kinds first, manifest or none: its
    // users would load a folder holding no recipe (F-362).
    Files::save(library / "parts" / "shared" / "Halves.h", "#pragma once\n");
    rows.row(
        "5 rename custom/mine custom/shared, the name a group's shared code has -> " +
        frame.ran(renamed,
                  {(custom / "mine").string(), (custom / "shared").string()},
                  {"recipes/custom"},
                  rows));
    Files::save(library / "parts" / "kit" / "Kit.h", "#pragma once\n");
    rows.row("6 rename custom/mine custom/Kit, library folder kit with no manifest -> " +
             frame.ran(renamed,
                       {(custom / "mine").string(), (custom / "Kit").string()},
                       {"recipes/custom"},
                       rows));
    rows.row("7 rename custom/mine custom/Contracts, no such folder -> " +
             frame.ran(renamed,
                       {(custom / "mine").string(), (custom / "Contracts").string()},
                       {"recipes/custom"},
                       rows));
    // One in the library's folder for a job, as postfx/, is a recipe as a kind's is.
    Files::save(library / "postfx" / "haze" / "view.vlp",
                "[manifest]\nversion = 1\n\n[node \"haze\"]\n");
    rows.row("8 rename custom/mine custom/haze, haze in the library's postfx/ -> " +
             frame.ran(renamed,
                       {(custom / "mine").string(), (custom / "haze").string()},
                       {"recipes/custom"},
                       rows));
    rows.row("9 rename postfx/haze postfx/mist -> " +
             frame.ran(renamed,
                       {(library / "postfx" / "haze").string(),
                        (library / "postfx" / "mist").string()},
                       {"recipes/vulpen/library/postfx"},
                       rows));
  });

  // New with no path makes what the folder's menu offers by a line it sends, holding the
  // folder's path whole; a blank in it splits the line's words (F-237). The fix moves
  // this row.
  bench.check("Files.cpp/Files::make_offered", [](Rows &rows) {
    Framed frame(rows, "my p");
    frame.typed_at = frame.project / "spin";
    rows.row("1 new at my p/spin, a node of a .vert -> " +
             frame.ran(made, {}, {"projects/my p/spin"}, rows));
  });

  // A start joined by its ways: each way's rows uncommented, and the rows that open and
  // close their block around them, as a shader's uniform block; a start written with
  // Windows line endings, each row's code ending in \r, as one with Linux's.
  bench.check("Ways.h/joined", [](Rows &rows) {
    const std::string start = "// layout(set = 1, binding = 0) uniform Pass {\n"
                              "//   float speed;   // [1] from you\n"
                              "//   float phase;   // [2] from the C++\n"
                              "// } pass;\n"
                              "void main() {}\n";
    for (const bool windows : {false, true}) {
      std::string text;
      for (const char each : start)
        text.append(windows && each == '\n' ? "\r" : "").push_back(each);
      // Ways.h's, which VP's joined of names would hide.
      rows.row(std::format("a dispatch's ways, {} line endings -> {}",
                           windows ? "Windows" : "Linux",
                           escaped(::joined(text, ::dispatch_ways))));
    }
  });
}

} // namespace VP::bench
