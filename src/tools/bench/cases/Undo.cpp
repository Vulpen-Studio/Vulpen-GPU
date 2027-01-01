#include "runtime/Undo.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <array>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

// runtime/Undo.cpp: a line's changes to files, taken back and run again (V08). Each row
// plants a tree in a folder of its own, runs one step through the undo's file port, as a
// line a person typed runs, then undo and redo, and shows the tree after each, with what
// each answered. The views are none: a step changes files alone here. It runs past 1200
// lines (CPP12), as each case plants its own tree and is read by itself.

namespace VP::bench {

namespace domain {
// A path in the row's folder, never above it, as an undo that goes wrong there would take
// the sandbox's other rows with it.
struct InsidePath {};
} // namespace domain

template <> struct Gen<domain::InsidePath> {
  using type = std::string;
  static std::vector<std::string> edges() {
    std::vector<std::string> all = Gen<domain::TreePath>::edges();
    std::erase(all, "..");
    return all;
  }
  static std::string random(Random &random) {
    const std::vector<std::string> all = edges();
    return all[random.below(all.size())];
  }
};

namespace {

using Change = std::function<void(FilePort &, const std::filesystem::path &)>;

struct Session {
  Log log{Level::error, "bench"};
  SandboxFiles files;
  NoProcesses processes;
  NoViews views{files};
  Commands port{log, files, processes};
  Undo undo{files, views, port};

  // The step's change, then something else between it and the undo, and maybe between
  // the undo and the redo; what each of the three left.
  std::string run(const std::filesystem::path &folder,
                  const Change &change,
                  const std::function<void()> &between = {},
                  const std::function<void()> &undone = {}) {
    undo.begin("the line", "");
    std::string said;
    try {
      change(undo.files(), folder);
      said = "done";
    } catch (const std::exception &failure) {
      said = "throws " + escaped(here(failure.what(), folder));
    }
    undo.end(std::nullopt);
    said += "; then " + tree_of(folder);
    if (between)
      between();
    for (const bool again : {false, true}) {
      if (again && undone)
        undone();
      ReplyCall call;
      said += again ? "; redo " : "; undo ";
      said += after(folder, [&] { undo.take_back(call, "", again); });
    }
    return said;
  }
};

std::string
stepped(const Rows &rows,
        const std::vector<std::string> &tree,
        const Change &change,
        const std::function<void(const std::filesystem::path &)> &between = {}) {
  const std::filesystem::path folder = planted(rows, tree);
  return rows.quiet([&] {
    Session session;
    return session.run(
        folder, change, between ? [&] { between(folder); } : std::function<void()>{});
  });
}

std::vector<std::string_view> words(std::string_view text) {
  std::vector<std::string_view> each;
  for (const auto word : std::views::split(text, ' '))
    each.emplace_back(word.begin(), word.end());
  return each;
}

// The views ./run.sh --ide hosts: the cli, the view vulpen started with, hosting the ide,
// both apps, the ide holding two desks' layout nodes, and the projects wave and tri. An
// edit replaces its view as Views::replace does, noting the view to the step first.
class AppViews final : public NoViews {
public:
  explicit AppViews(FilePort &files) : NoViews(files) {
    _views[""].nodes = {{.name = "terminal"}};
    View &app = _views["ide"];
    app.nodes = {{.name = "menubar", .params = {{"x", "0"}}},
                 {.name = "d1"},
                 {.name = "d1.split", .params = {{"ratio", "0.5"}}},
                 {.name = "d1.tabs", .params = {{"shown", "1"}}},
                 {.name = "d1.tabs.one"},
                 {.name = "d2"},
                 {.name = "d2.split", .params = {{"ratio", "0.5"}}}};
    app.connections = {
        {.name = "c1", .from = {"d1.split", "out"}, .to = {{"d1.tabs", "in"}}}};
    _made = app.connections;
    for (const char *const name : {"wave", "tri"})
      _views[name].nodes = {{.name = "a"}};
  }
  Undo *undo = nullptr;

  // set <node> <key>=<value>, log <node> <level>, as node set log= does, add <node>,
  // remove <node> and the nodes in it, as node remove does, move <node> <before>, as node
  // move does, connect <name> <from> <to>, disconnect <name>, or host <view>, as view
  // load does.
  void edit(std::string_view name, std::string_view line) {
    View view = _views.at(std::string(name));
    const std::vector<std::string_view> word = words(line);
    if (word[0] == "set") {
      Node &node = *std::ranges::find(view.nodes, word[1], &Node::name);
      const std::size_t equals = word[2].find('=');
      const std::string key(word[2].substr(0, equals));
      std::erase_if(node.params, [&](const Param &param) { return param.key == key; });
      node.params.push_back({key, std::string(word[2].substr(equals + 1))});
    } else if (word[0] == "log") {
      std::ranges::find(view.nodes, word[1], &Node::name)->log = std::string(word[2]);
    } else if (word[0] == "add") {
      view.nodes.push_back({.name = std::string(word[1])});
    } else if (word[0] == "remove") {
      const auto ends_here = [&](const Endpoint &end) {
        return within(end.node, word[1]);
      };
      for (Connection &connection : view.connections)
        std::erase_if(connection.to, ends_here);
      std::erase_if(view.connections, [&](const Connection &connection) {
        return ends_here(connection.from) || connection.to.empty();
      });
      std::erase_if(view.nodes,
                    [&](const Node &node) { return within(node.name, word[1]); });
    } else if (word[0] == "host") {
      view.children.push_back({.name = std::string(word[1])});
    } else if (word[0] == "move") {
      const auto moving = std::ranges::stable_partition(
          view.nodes, [&](const Node &node) { return !within(node.name, word[1]); });
      std::vector<Node> moved(moving.begin(), moving.end());
      view.nodes.erase(moving.begin(), moving.end());
      view.nodes.insert(std::ranges::find(view.nodes, word[2], &Node::name),
                        moved.begin(),
                        moved.end());
    } else if (word[0] == "connect") {
      view.connections.push_back({.name = std::string(word[1]),
                                  .from = {std::string(word[2]), "out"},
                                  .to = {{std::string(word[3]), "in"}}});
    } else {
      std::erase_if(view.connections, [&](const Connection &connection) {
        return connection.name == word[1];
      });
    }
    replace(name, std::move(view));
  }
  // The ide's nodes with their params and log, its connections, one a line remade with
  // its ends, and the views it hosts, then wave's nodes.
  std::string shown() const {
    const auto nodes = [](const View &view) {
      std::vector<std::string> each;
      for (const Node &node : view.nodes) {
        std::string text = node.name;
        for (const Param &param : node.params)
          text += std::format(" {}={}", param.key, param.value);
        if (!node.log.empty())
          text += " log=" + node.log;
        each.push_back(std::move(text));
      }
      return joined(each);
    };
    const View &ide = _views.at("ide");
    std::vector<std::string> connections;
    for (const Connection &connection : ide.connections) {
      const Connection *const first = named(_made, connection.name);
      connections.push_back(first && !(*first == connection)
                                ? std::format("{} {}>{}",
                                              connection.name,
                                              connection.from.node,
                                              connection.to.front().node)
                                : connection.name);
    }
    std::vector<std::string> hosted;
    for (const Child &child : ide.children)
      hosted.push_back(child.name);
    return std::format("ide [{}] [{}]{}, wave [{}]",
                       nodes(ide),
                       joined(connections),
                       hosted.empty() ? "" : std::format(" hosts [{}]", joined(hosted)),
                       nodes(_views.at("wave")));
  }

  const View *find(std::string_view name) override {
    const auto found = _views.find(name);
    return found == _views.end() ? nullptr : &found->second;
  }
  const View *unfolded(std::string_view name) override {
    return find(name);
  }
  std::vector<std::string> names() override {
    return {"", "ide", "wave", "tri"};
  }
  void replace(std::string_view name, View view) override {
    View &now = _views.at(std::string(name));
    undo->note(name, name == "wave" || name == "tri", now, view);
    now = std::move(view);
  }
  // As the manifest refuses them: a connection to no node, a node inside none.
  void unfolds(const View &view) override {
    for (const Connection &connection : view.connections)
      for (const Endpoint &end : connection.to)
        for (const Endpoint *const each : {&connection.from, &end})
          if (!named(view.nodes, each->node))
            throw std::runtime_error(std::format(
                "connection {} joins {}, which is no node", connection.name, each->node));
    for (const Node &node : view.nodes)
      if (const std::size_t dot = node.name.rfind('.');
          dot != std::string::npos && !named(view.nodes, node.name.substr(0, dot)))
        throw std::runtime_error(std::format("node {} is inside {}, which is no node",
                                             node.name,
                                             node.name.substr(0, dot)));
  }
  std::optional<std::string> host_of(std::string_view name) override {
    return name.empty() ? std::nullopt : std::optional<std::string>("");
  }
  // As the views end a step: a part's answer's, as the rows' own steps end by hand.
  std::string end_step(std::optional<Groups> groups) override {
    undo->end(groups);
    return {};
  }
  void join_step(std::size_t group) override {
    undo->join(group);
  }
  bool played() override {
    return false; // an app among them
  }

private:
  std::map<std::string, View, std::less<>> _views;
  std::vector<Connection> _made; // the ide's as it starts
};

// `edit <view> <edit>...` as AppViews::edit does it, a primitive the log keeps, as a
// part's line that changes a view is.
class Editing final : public CommandHandler {
public:
  explicit Editing(AppViews &views) : _views(views) {}
  void command(Call &call) override {
    std::string edit;
    for (const std::string_view word : call.arguments().subspan(1))
      edit.append(edit.empty() ? "" : " ").append(word);
    _views.edit(call.arguments().front(), edit);
  }

private:
  AppViews &_views;
};

// Each line as `<current>> <line>`, run while lines go to the view current names: `look
// <edit>`, a line to the ide that no step keeps, as one moving where a person looks;
// `<view>: undo` or `<view>: redo`; or `<view>: <edit>`, a step (AppViews::edit), with
// ` and <view>: <edit>` for each other view the line changes, as a script it runs may.
// What each answered and left, then how many steps each view can undo.
std::string run_views(std::span<const std::string_view> lines) {
  Log log{Level::error, "bench"};
  SandboxFiles files;
  NoProcesses processes;
  AppViews views{files};
  Commands port{log, files, processes};
  Undo undo{files, views, port};
  views.undo = &undo;
  port.look_in(views);
  std::string said;
  for (const std::string_view line : lines) {
    const std::size_t mark = line.find("> ");
    port.switch_to(line.substr(0, mark));
    const std::string_view rest = line.substr(mark + 2);
    ReplyCall call;
    std::string answered = "done";
    try {
      const std::size_t colon = rest.find(": ");
      const std::string view(rest.substr(0, colon));
      if (rest.starts_with("look ")) {
        views.edit("ide", rest.substr(5));
      } else if (const std::string_view command = rest.substr(colon + 2);
                 command == "undo" || command == "redo") {
        undo.take_back(call, view, command == "redo");
      } else {
        undo.begin(rest, view);
        std::string_view in = view;
        std::string_view edits = command;
        for (std::size_t also = 0; also != std::string_view::npos;) {
          also = edits.find(" and ");
          views.edit(in, edits.substr(0, also));
          if (also != std::string_view::npos) {
            const std::string_view next = edits.substr(also + 5);
            in = next.substr(0, next.find(": "));
            edits = next.substr(in.size() + 2);
          }
        }
        if (undo.end(std::nullopt))
          answered = "done, in the start view";
      }
      if (!call.replies.empty())
        answered = call.replies.front();
    } catch (const std::exception &failure) {
      answered = "refused: " + escaped(failure.what());
    }
    said += std::format(
        "{}{} -> {}; {}", said.empty() ? "" : " / ", line, answered, views.shown());
  }
  return std::format("{}; wave can undo {}, tri {}, the cli {}, the ide {}",
                     said,
                     undo.done("wave"),
                     undo.done("tri"),
                     undo.done(""),
                     undo.done("ide"));
}

} // namespace

void cases(Bench &bench) {
  bench.sweep(
      "Undo.cpp/a save",
      [](const Rows &rows, const std::vector<std::string> &tree, std::string_view file) {
        return stepped(
            rows, tree, [&](FilePort &files, const std::filesystem::path &folder) {
              files.save((folder / file).string(), "new");
            });
      },
      domain::Tree{},
      domain::InsidePath{});
  bench.sweep(
      "Undo.cpp/a remove",
      [](const Rows &rows, const std::vector<std::string> &tree, std::string_view file) {
        return stepped(
            rows, tree, [&](FilePort &files, const std::filesystem::path &folder) {
              files.remove((folder / file).string());
            });
      },
      domain::Tree{},
      domain::InsidePath{});
  bench.sweep(
      "Undo.cpp/a rename",
      [](const Rows &rows,
         const std::vector<std::string> &tree,
         std::string_view from,
         std::string_view to) {
        return stepped(
            rows, tree, [&](FilePort &files, const std::filesystem::path &folder) {
              files.rename((folder / from).string(), (folder / to).string());
            });
      },
      domain::Tree{},
      domain::InsidePath{},
      domain::InsidePath{});
  bench.sweep(
      "Undo.cpp/a copy",
      [](const Rows &rows,
         const std::vector<std::string> &tree,
         std::string_view from,
         std::string_view to) {
        return stepped(
            rows, tree, [&](FilePort &files, const std::filesystem::path &folder) {
              files.copy((folder / from).string(), (folder / to).string());
            });
      },
      domain::Tree{},
      domain::InsidePath{},
      domain::InsidePath{});
  // A copy brings a link as the link (F-235), so its undo takes the link alone: what it
  // leads to, a folder outside the copy, stays whole. Before, undo walked into the link
  // and deleted each file there, which no redo brings back.
  bench.check("Undo.cpp/a copy of a folder holding a link", [](Rows &rows) {
    if (!links(rows))
      return;
    rows.row(stepped(rows,
                     {"kit/kit.comp=// kit", "outside/x=outside"},
                     [](FilePort &files, const std::filesystem::path &folder) {
                       std::error_code failed;
                       std::filesystem::create_directory_symlink(
                           "../outside", folder / "kit" / "assets", failed);
                       if (failed)
                         throw std::runtime_error("no link to a folder can be made here");
                       files.copy((folder / "kit").string(), (folder / "kit2").string());
                     }));
    // A copy that is itself a link is the link alone, so a file another program writes
    // where it leads since is none of the step's: undo takes the link back (F-361).
    rows.row(stepped(
        rows,
        {"outside/x=outside"},
        [](FilePort &files, const std::filesystem::path &folder) {
          std::error_code failed;
          std::filesystem::create_directory_symlink("outside", folder / "assets", failed);
          if (failed)
            throw std::runtime_error("no link to a folder can be made here");
          files.copy((folder / "assets").string(), (folder / "assets2").string());
        },
        [](const std::filesystem::path &folder) {
          Files::save(folder / "outside" / "y", "theirs");
        }));
    // A link to a file, and one leading nowhere, copied: undo takes the link alone.
    // A file another program puts in the copied link's place since, by a save that
    // renames over it, is a person's, and refuses the undo; Vulpen's own save writes
    // through a link, so the link is still the copy's and the file it leads to keeps
    // the text; a link inside a copied folder whose file is written since is still the
    // copy's too (F-361).
    const auto linking =
        [](std::string target, std::string link, std::string from, std::string to) {
          return [=](FilePort &files, const std::filesystem::path &folder) {
            std::error_code failed;
            std::filesystem::create_symlink(target, folder / link, failed);
            if (failed)
              throw std::runtime_error("no link can be made here");
            files.copy((folder / from).string(), (folder / to).string());
          };
        };
    rows.row("a link to a file copied -> " +
             stepped(rows, {"note=mine"}, linking("note", "link", "link", "link2")));
    rows.row("a link to nothing copied -> " +
             stepped(rows, {"a=1"}, linking("gone", "link", "link", "link2")));
    rows.row("a link to a file copied, then a file saved by rename in its place -> " +
             stepped(rows,
                     {"note=mine"},
                     linking("note", "link", "link", "link2"),
                     [](const std::filesystem::path &folder) {
                       Files::remove(folder / "link2");
                       Files::save(folder / "link2", "my text");
                     }));
    rows.row("a link to a file copied, then saved, which writes through it -> " +
             stepped(rows,
                     {"note=mine"},
                     linking("note", "link", "link", "link2"),
                     [](const std::filesystem::path &folder) {
                       Files::save(folder / "link2", "my text");
                     }));
    // A link moved to another folder, as remove moves one into the trash, whose words
    // lead nowhere from there: undo moves it back.
    rows.row("a link to a file moved where it leads nowhere -> " +
             stepped(rows,
                     {"note=mine", "bin/"},
                     [](FilePort &files, const std::filesystem::path &folder) {
                       std::error_code failed;
                       std::filesystem::create_symlink("note", folder / "link", failed);
                       if (failed)
                         throw std::runtime_error("no link can be made here");
                       files.rename((folder / "link").string(),
                                    (folder / "bin" / "link").string());
                     }));
    rows.row("kit holding a link to a file copied, then the file written -> " +
             stepped(rows,
                     {"kit/", "note=mine"},
                     linking("../note", "kit/link", "kit", "kit2"),
                     [](const std::filesystem::path &folder) {
                       Files::save(folder / "note", "theirs");
                     }));
  });
  bench.sweep(
      "Undo.cpp/a folder made",
      [](const Rows &rows, const std::vector<std::string> &tree, std::string_view made) {
        return stepped(
            rows, tree, [&](FilePort &files, const std::filesystem::path &folder) {
              files.make((folder / made).string());
            });
      },
      domain::Tree{},
      domain::InsidePath{});

  // What parts keep in a session folder (.vulpen/), as a desk's layout, is no step: a
  // save, a folder made, a move between two hidden paths there leave undo nothing to take
  // back. A move between a hidden path and one in sight, as remove's into the trash, is a
  // step, both ways.
  bench.check("Undo.cpp/hidden files", [](Rows &rows) {
    struct Case {
      std::string_view said;
      std::vector<std::string> tree;
      Change change;
    };
    const std::vector<Case> cases{
        {"save .vulpen/a",
         {".vulpen/", ".vulpen/a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.save((folder / ".vulpen" / "a").string(), "new");
         }},
        {"save d/.vulpen/x/y",
         {"d/", "d/.vulpen/", "d/.vulpen/x/"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.save((folder / "d" / ".vulpen" / "x" / "y").string(), "new");
         }},
        {"make .vulpen/f",
         {".vulpen/"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / ".vulpen" / "f").string());
         }},
        {"rename .vulpen/a to .vulpen/b",
         {".vulpen/", ".vulpen/a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.rename((folder / ".vulpen" / "a").string(),
                        (folder / ".vulpen" / "b").string());
         }},
        {"rename .p/a to .p/b, .p a project's own folder",
         {".p/", ".p/view.vlp=v", ".p/a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.rename((folder / ".p" / "a").string(), (folder / ".p" / "b").string());
         }},
        {"rename a to .vulpen/trash/a",
         {"a=1", ".vulpen/", ".vulpen/trash/"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.rename((folder / "a").string(),
                        (folder / ".vulpen" / "trash" / "a").string());
         }},
        {"rename .vulpen/trash/a to a",
         {".vulpen/", ".vulpen/trash/", ".vulpen/trash/a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.rename((folder / ".vulpen" / "trash" / "a").string(),
                        (folder / "a").string());
         }},
    };
    for (const Case &each : cases)
      rows.row(std::format("{} -> {}", each.said, stepped(rows, each.tree, each.change)));
  });

  // A person's own editor saves a file between the step and the undo, as the undo's
  // comment says it refuses to lose: "What would lose a change made since is refused
  // before anything changes."
  bench.check("Undo.cpp/a change made since", [](Rows &rows) {
    struct Case {
      std::string_view said;
      std::vector<std::string> tree;
      Change change;
      std::string_view since;
    };
    const std::vector<Case> cases{
        {"a save of a, then a's text changed",
         {"a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.save((folder / "a").string(), "2");
         },
         "a"},
        {"a folder d made, then d/notes saved in it",
         {},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / "d").string());
         },
         "d/notes"},
        {"d copied to e, then e/notes saved in it",
         {"d/", "d/b=2"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.copy((folder / "d").string(), (folder / "e").string());
         },
         "e/notes"},
        {"a renamed to b, then a made again",
         {"a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.rename((folder / "a").string(), (folder / "b").string());
         },
         "a"},
        {"a copied onto b, which is there, refused; then c saved",
         {"a=1", "b/", "b/keep=mine"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.copy((folder / "a").string(), (folder / "b").string());
         },
         "c"},
        {"d made where d is, refused; then c saved",
         {"d/", "d/keep=mine"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / "d").string());
         },
         "c"},
    };
    for (const Case &each : cases) {
      const std::string since(each.since);
      rows.row(std::format(
          "{} -> {}",
          each.said,
          stepped(rows, each.tree, each.change, [&](const std::filesystem::path &folder) {
            Files::save(folder / since, "mine");
          })));
    }
  });

  // A folder nobody may write in stops the undo of the first of two saves, after the
  // second's: what it had taken back is put back, and the step undoes whole once the
  // folder is writable again (RV10).
  bench.check("Undo.cpp/an undo that fails part way", [](Rows &rows) {
    const std::filesystem::path folder = planted(rows, {"a=1", "d/", "d/b=1"});
    const auto save_both = [](FilePort &files, const std::filesystem::path &in) {
      files.save((in / "d" / "b").string(), "2");
      files.save((in / "a").string(), "2");
    };
    const auto holds = [&] {
      return std::format(
          "a={} d/b={}", Files::text(folder / "a"), Files::text(folder / "d" / "b"));
    };
    rows.row(rows.quiet([&] {
      Log log{Level::error, "bench"};
      SandboxFiles files;
      NoProcesses processes;
      AppViews views{files};
      Commands port{log, files, processes};
      Undo undo{files, views, port};
      views.undo = &undo;
      port.look_in(views);
      undo.begin("both", "");
      save_both(undo.files(), folder);
      undo.end(std::nullopt);
      std::string said = "saved " + holds();
      for (const bool writable : {false, true}) {
        std::filesystem::permissions(folder / "d",
                                     std::filesystem::perms::owner_write,
                                     writable ? std::filesystem::perm_options::add
                                              : std::filesystem::perm_options::remove);
        ReplyCall call;
        try {
          undo.take_back(call, "", false);
          said += " / undone";
        } catch (const std::exception &failure) {
          said += " / refused: " + here(escaped(failure.what()), folder);
        }
        said += ", " + holds();
      }
      return said;
    }));
  });

  // Another program puts something where a redo would make a folder or a copy again, or
  // takes a copy's source, after the undo: the redo refuses before it makes anything, so
  // the step stays whole to redo once the person cleared the way.
  bench.check("Undo.cpp/a redo whose path was taken since", [](Rows &rows) {
    struct Case {
      std::string_view said;
      std::vector<std::string> tree;
      Change change;
      std::function<void(const std::filesystem::path &)> undone;
    };
    const std::vector<Case> cases{
        {"d and e made, then e saved after the undo",
         {},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / "d").string());
           files.make((folder / "e").string());
         },
         [](const std::filesystem::path &folder) { Files::save(folder / "e", "mine"); }},
        {"d made and a copied to b, then b saved after the undo",
         {"a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / "d").string());
           files.copy((folder / "a").string(), (folder / "b").string());
         },
         [](const std::filesystem::path &folder) { Files::save(folder / "b", "mine"); }},
        // x keeps the folder, which Files::remove deletes once it holds nothing.
        {"d made and a copied to b, then a removed after the undo",
         {"a=1", "x=0"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / "d").string());
           files.copy((folder / "a").string(), (folder / "b").string());
         },
         [](const std::filesystem::path &folder) { Files::remove(folder / "a"); }},
    };
    for (const Case &each : cases) {
      const std::filesystem::path folder = planted(rows, each.tree);
      rows.row(std::format("{} -> {}", each.said, rows.quiet([&] {
        Session session;
        return session.run(folder, each.change, {}, [&] { each.undone(folder); });
      })));
    }
  });

  // A step of several changes: what a later one puts inside a folder an earlier one made
  // is the step's own, so undo takes the folder back whole, refusing nothing.
  bench.check("Undo.cpp/a step of several changes", [](Rows &rows) {
    struct Case {
      std::string_view said;
      std::vector<std::string> tree;
      Change change;
    };
    const std::vector<Case> cases{
        {"d made, then a copied into it",
         {"a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / "d").string());
           files.copy((folder / "a").string(), (folder / "d" / "a").string());
         }},
        {"d made, then d/x saved in it, as node new makes a node",
         {},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / "d").string());
           files.save((folder / "d" / "x").string(), "1");
         }},
        {"d made, d/x saved, then renamed to d/y",
         {},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.make((folder / "d").string());
           files.save((folder / "d" / "x").string(), "1");
           files.rename((folder / "d" / "x").string(), (folder / "d" / "y").string());
         }},
        {"a saved twice",
         {"a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.save((folder / "a").string(), "2");
           files.save((folder / "a").string(), "3");
         }},
        {"a renamed to b, then a saved anew",
         {"a=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.rename((folder / "a").string(), (folder / "b").string());
           files.save((folder / "a").string(), "new");
         }},
        {"d renamed to e, then e/x saved",
         {"d/", "d/x=1"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.rename((folder / "d").string(), (folder / "e").string());
           files.save((folder / "e" / "x").string(), "2");
         }},
        {"a removed, then b renamed to a",
         {"a=1", "b=2"},
         [](FilePort &files, const std::filesystem::path &folder) {
           files.remove((folder / "a").string());
           files.rename((folder / "b").string(), (folder / "a").string());
         }},
    };
    for (const Case &each : cases)
      rows.row(std::format("{} -> {}", each.said, stepped(rows, each.tree, each.change)));
  });

  // Each view keeps its own steps, so undo in one takes back none of another's; of two
  // steps of different views that changed the same file, the later goes back first and
  // the earlier comes again first, so neither brings a file back over the other's change.
  bench.check("Undo.cpp/each view's own", [](Rows &rows) {
    struct Case {
      std::string_view said;
      // Each `<view>: save <file> <text>`, as a step of that view, or `<view>: undo` or
      // `<view>: redo`, or `<view>: saves <file> <count>`, as many steps saving 1, 2 on.
      std::vector<std::string_view> lines;
    };
    const std::vector<Case> cases{
        {"two views, a file each",
         {"a: save x 1", "b: save y 2", "a: undo", "b: undo", "a: redo"}},
        {"two views, one file",
         {"a: save x 1",
          "b: save x 2",
          "a: undo",
          "b: undo",
          "a: undo",
          "b: redo",
          "a: redo",
          "b: redo"}},
        {"nothing in a view", {"b: save x 1", "a: undo", "b: undo", "a: redo"}},
        {"a step over one taken back",
         {"a: save x 1", "a: undo", "b: save x 2", "a: redo", "b: undo", "a: redo"}},
        {"a step over the first of two taken back",
         {"a: save x 1",
          "a: save y 2",
          "a: undo",
          "a: undo",
          "b: save x 3",
          "a: redo",
          "b: undo",
          "a: redo"}},
        {"steps of another view past the room, over two taken back",
         {"a: save x 1",
          "a: save y 2",
          "a: undo",
          "a: undo",
          "b: saves z 120",
          "a: redo",
          "b: saves z 2",
          "a: redo"}},
        {"every step the room holds taken back, then one of another view",
         {"a: saves x 100", "a: undo 100", "b: save z 1", "a: redo", "b: undo"}},
    };
    for (const Case &each : cases) {
      const std::filesystem::path folder = planted(rows, {"x=0"});
      rows.row(std::format("{} -> {}", each.said, rows.quiet([&] {
        Session session;
        std::string said;
        for (const std::string_view line : each.lines) {
          const std::size_t colon = line.find(": ");
          const std::string view(line.substr(0, colon));
          const std::string_view command = line.substr(colon + 2);
          ReplyCall call;
          const std::string answered = after(folder, [&] {
            if (command == "undo" || command == "redo")
              return session.undo.take_back(call, view, command == "redo");
            const std::size_t blank = command.rfind(' ');
            const std::string_view last = command.substr(blank + 1);
            const bool many = !command.starts_with("save ");
            const std::size_t count = many ? std::stoul(std::string(last)) : 1;
            if (command.starts_with("undo ")) {
              for (std::size_t step = 0; step < count; ++step) {
                ReplyCall unsaid;
                session.undo.take_back(unsaid, view, false);
              }
              return;
            }
            const std::size_t from = command.find(' ') + 1;
            const std::filesystem::path file =
                folder / command.substr(from, blank - from);
            for (std::size_t step = 1; step <= count; ++step) {
              session.undo.begin(line, view);
              session.undo.files().save(file.string(),
                                        many ? std::to_string(step) : std::string(last));
              session.undo.end(std::nullopt);
            }
          });
          said += std::format("{}{}: {}{}",
                              said.empty() ? "" : " / ",
                              line,
                              call.replies.empty() ? "" : call.replies.front() + ", ",
                              answered);
        }
        return std::format("{}; a can undo {}, b {}",
                           said,
                           session.undo.done("a"),
                           session.undo.done("b"));
      })));
    }
  });

  // A line to an app's view is a step of that view, whichever view was current, as a
  // desk's layout line is the ide's and a line to the start view, `: …`, the start
  // view's, so undo in a project takes back only that project's own lines. An app's
  // view comes back only in what its step changed: the params it set, the nodes it
  // added, removed or moved, back where they were, and its connections. So what lines
  // moved only where a person looks stays, as a part's lines between the steps do,
  // unless the step changed that node too, and all of a node it changed more than the
  // params of, as its log. A node goes back after the nearest one before it that is
  // still there, and the views the ide hosts come back too.
  bench.check("Undo.cpp/an app's view, by what each step changed", [](Rows &rows) {
    struct Case {
      std::string_view said;
      std::vector<std::string_view> lines;
    };
    const std::vector<Case> cases{
        {"a project's own step and the ide's, each in its own view",
         {"wave> wave: add c",
          "wave> ide: set d1.split ratio=0.3",
          "tri> ide: set d2.split ratio=0.7",
          "wave> look set d1.tabs shown=2",
          "wave> wave: undo",
          "wave> wave: undo",
          "tri> ide: undo",
          "tri> ide: undo",
          "tri> ide: redo",
          "wave> wave: redo"}},
        {"the start view's line stays its own",
         {"wave> ide: set d1.split ratio=0.3",
          "wave> : set terminal rows=5",
          "wave> wave: undo",
          "wave> : undo",
          "wave> ide: undo",
          "> : redo"}},
        {"a node the start view's line makes, which end says, and a param it does not",
         {"> : add shot", "wave> : set shot frames=2", "wave> wave: add c", "> : undo"}},
        {"one node changed by two lines",
         {"wave> ide: set menubar x=1",
          "tri> ide: set menubar x=2",
          "wave> ide: undo",
          "tri> ide: undo"}},
        {"a move, a remove and a connection, each back where it was",
         {"wave> ide: move d1.tabs d1.split",
          "tri> ide: add d2.extra",
          "wave> ide: disconnect c1",
          "wave> ide: remove d1.tabs",
          "wave> look add d2.looked",
          "wave> ide: undo",
          "wave> ide: undo",
          "wave> ide: undo",
          "tri> ide: undo",
          "wave> ide: redo"}},
        {"a connection made, then taken",
         {"wave> ide: connect c2 d1.split d1.tabs",
          "tri> ide: disconnect c2",
          "wave> ide: undo",
          "tri> ide: undo",
          "wave> ide: undo"}},
        {"a line to the ide while it is current stays the ide's",
         {"ide> ide: set d1.split ratio=0.3", "wave> wave: undo", "ide> ide: undo"}},
        {"a node whose log a step set gets it back, the params since kept (V08, F-373)",
         {"wave> ide: log d1.split debug",
          "tri> look set d1.split ratio=0.9",
          "wave> ide: undo",
          "wave> ide: redo"}},
        {"a connection a step remade comes back whole",
         {"wave> ide: disconnect c1 and ide: connect c1 d2.split d1.tabs",
          "tri> look set d2.split ratio=0.7",
          "wave> ide: undo",
          "wave> ide: redo"}},
        {"a node back after the nearest before it that a later line left",
         {"wave> ide: remove d2",
          "tri> look remove d1.tabs.one",
          "wave> ide: undo",
          "wave> ide: redo"}},
        {"a view a line to the ide hosted there",
         {"wave> ide: host x",
          "tri> look set d2.split ratio=0.7",
          "wave> ide: undo",
          "wave> ide: redo"}},
    };
    for (const Case &each : cases)
      rows.row(std::format(
          "{} -> {}", each.said, rows.quiet([&] { return run_views(each.lines); })));
  });

  // A part's line answering a person's joins that line's step: undo takes back what both
  // changed, as the log hides both, and redo brings both back. A group no step owns
  // joins none, nor one a later step that changed a view follows, and what the line
  // changed then stays. A part's undo joining it, as the graph's key sends one, takes
  // that step back, the step being no less the person's for the join.
  bench.check("Undo.cpp/Undo::join", [](Rows &rows) {
    for (const auto &[said, group, after, undoing] :
         std::vector<std::tuple<std::string_view, std::size_t, bool, bool>>{
             {"the step's group", 0, false, false},
             {"the step's group, a later step changing a view", 0, true, false},
             {"a group no step owns", 1, false, false},
             {"the step's group, by a part's undo", 0, false, true}}) {
      rows.row(std::format("{} -> {}", said, rows.quiet([&] {
        Log log{Level::error, "bench"};
        SandboxFiles files;
        NoProcesses processes;
        AppViews views{files};
        Commands port{log, files, processes};
        Undo undo{files, views, port};
        views.undo = &undo;
        port.look_in(views);
        port.send("view switch"); // which opens the session's group 0
        const auto step = [&](std::string_view edit, std::optional<Groups> groups) {
          undo.begin(std::format("ide: {}", edit), "ide");
          views.edit("ide", edit);
          undo.end(groups);
        };
        step("set d1.split ratio=0.3", Groups{.first = 0, .last = 0});
        if (after)
          step("set d2.split ratio=0.7", std::nullopt);
        undo.join(group);
        if (!undoing) {
          views.edit("ide", "add d1.answer");
          undo.end(std::nullopt);
        }
        std::string shown = views.shown();
        for (const bool again : {false, false, true, true}) {
          ReplyCall call;
          try {
            undo.take_back(call, "ide", again);
            shown += std::format(" / {} -> {}", call.replies.front(), views.shown());
          } catch (const std::exception &failure) {
            shown += std::format(" / refused: {}", escaped(failure.what()));
          }
        }
        return shown;
      })));
    }
  });

  // A part's answer by the group of the line it answers, after a line with no step, as a
  // switch's: the step takes what the answer changed and none of what that line changed,
  // so undo leaves that as the log keeps it, takes back the answer and then the line, and
  // hides the answer's group with the line's; redo the other way. A step done since that
  // changed a view leaves the answer to no step, and so does a line undo took back first.
  bench.check("Undo.cpp/Undo::join, an answer later", [](Rows &rows) {
    for (const auto &[said, stepped, undone] :
         std::vector<std::tuple<std::string_view, bool, bool>>{
             {"after a line with no step", false, false},
             {"after a step that changed a view", true, false},
             {"to a line undo took back", false, true}}) {
      rows.row(std::format("{} -> {}", said, rows.quiet([&] {
        Log log{Level::error, "bench"};
        SandboxFiles files;
        NoProcesses processes;
        AppViews views{files};
        Commands port{log, files, processes};
        Undo undo{files, views, port};
        views.undo = &undo;
        port.look_in(views);
        Editing editing{views};
        port.add("edit <view> <value>...", "edits a view", editing, Primitive::edit);
        const auto step = [&](std::string_view edit, std::size_t group) {
          undo.begin(std::format("ide: {}", edit), "ide");
          port.send(std::format("edit ide {}", edit));
          undo.end(Groups{.first = group, .last = group});
        };
        std::string shown;
        const auto show = [&](std::string_view what) {
          shown += std::format("{}{} -> {}; log {}",
                               shown.empty() ? "" : " / ",
                               what,
                               views.shown(),
                               escaped(port.session_lines({})));
        };
        const auto take_back = [&](bool again) {
          ReplyCall call;
          try {
            undo.take_back(call, "ide", again);
            show(call.replies.front());
          } catch (const std::exception &failure) {
            show(std::format("refused: {}", escaped(failure.what())));
          }
        };
        step("set d1.split ratio=0.3", 0);
        if (stepped)
          step("set d2.split ratio=0.9", 1);
        else
          port.send("edit ide set d2.split ratio=0.9");
        if (undone)
          take_back(false);
        const std::array answer{std::string("edit ide set d1.tabs shown=2")};
        port.send_answering({.group = 0}, answer);
        show("answered");
        for (const bool again : {false, false, true, true})
          take_back(again);
        return shown;
      })));
    }
  });

  // A line and a part's answer to it, each changing the ide: undo takes back the answer
  // and then the line, redo the other way, and the check before either builds each from
  // what the one before it left, as the views are replaced in turn, so a connection the
  // answer made to a node the line added goes before the node and comes after it again.
  bench.check("Undo.cpp/a line and its answer, checked in turn", [](Rows &rows) {
    rows.row(rows.quiet([&] {
      Log log{Level::error, "bench"};
      SandboxFiles files;
      NoProcesses processes;
      AppViews views{files};
      Commands port{log, files, processes};
      Undo undo{files, views, port};
      views.undo = &undo;
      port.look_in(views);
      Editing editing{views};
      port.add("edit <view> <value>...", "edits a view", editing, Primitive::edit);
      std::string shown;
      const auto show = [&](std::string_view what) {
        shown +=
            std::format("{}{} -> {}", shown.empty() ? "" : " / ", what, views.shown());
      };
      undo.begin("ide: add d3", "ide");
      port.send("edit ide add d3");
      undo.end(Groups{.first = 0, .last = 0});
      const std::array answer{std::string("edit ide connect c3 d3 d1.tabs")};
      port.send_answering({.group = 0}, answer);
      show("a line and its answer");
      for (const bool again : {false, true}) {
        ReplyCall call;
        try {
          undo.take_back(call, "ide", again);
          show(call.replies.front());
        } catch (const std::exception &failure) {
          show(std::format("refused: {}", escaped(failure.what())));
        }
      }
      return shown;
    }));
  });

  // A line no step keeps that the log keeps, as a part's own, changed what a step before
  // it changed: undo and redo leave that as the line left it, as a replay of the log
  // would (V08). One before the step, an undo's answer, which no log keeps, and undo's
  // own changes leave nothing so. A project's counts as an app's (F-429).
  bench.check("Undo.cpp/a later line no step keeps", [](Rows &rows) {
    for (const auto &[said, view, lines] :
         std::vector<std::tuple<std::string_view,
                                std::string_view,
                                std::vector<std::string_view>>>{
             {"a param", "ide", {"step d1.split", "line d1.split", "undo", "redo"}},
             {"a param, before the step",
              "ide",
              {"step d2.split", "line d1.split", "step d1.split", "undo", "redo"}},
             {"an undo's answer",
              "ide",
              {"step d1.split", "undo", "answer d1.split", "redo", "undo"}},
             {"a line whose step was dropped",
              "ide",
              {"step d1.split", "drop d1.split", "undo", "redo"}},
             {"a project's", "wave", {"step a", "line a", "undo", "redo"}}}) {
      rows.row(std::format("{} -> {}", said, rows.quiet([&] {
        Log log{Level::error, "bench"};
        SandboxFiles files;
        NoProcesses processes;
        AppViews views{files};
        Commands port{log, files, processes};
        Undo undo{files, views, port};
        views.undo = &undo;
        port.look_in(views);
        Editing editing{views};
        port.add("edit <view> <value>...", "edits a view", editing, Primitive::edit);
        std::size_t value = 0;
        std::size_t group = 0; // each line's own, as no person's line came before
        std::string shown;
        for (const std::string_view line : lines) {
          const std::string_view node = line.substr(line.find(' ') + 1);
          const std::string edit = std::format(
              "edit {} set {} {}=0.{}", view, node, node == "a" ? "x" : "ratio", ++value);
          ReplyCall call;
          if (line.starts_with("step")) {
            undo.begin(edit, view);
            port.send(edit);
            undo.end(Groups{.first = group, .last = group});
            ++group;
          } else if (line.starts_with("line")) {
            port.send(edit);
            ++group;
          } else if (line.starts_with("drop")) {
            undo.begin(edit, view);
            port.send(edit);
            undo.drop();
            ++group;
          } else if (line.starts_with("answer")) {
            port.send_answering({.group = 0, .kept = false}, std::array{edit});
            ++group;
          } else {
            undo.take_back(call, view, line == "redo");
          }
          shown += std::format("{}{} -> {}",
                               shown.empty() ? "" : " / ",
                               line.starts_with("undo") || line.starts_with("redo")
                                   ? std::string(line)
                                   : edit.substr(5),
                               views.shown());
        }
        return std::format("{}; log {}", shown, escaped(port.session_lines({})));
      })));
    }
  });

  // A line to a project that changed the ide too, as the docking's answer to it may, is
  // the project's step, which brings back only the project: what it changed of the ide
  // stays, and so do its lines in the log, kept under the view each addresses, as a
  // replay of the log would leave it (V08). A step of the ide's before it passes it
  // over, as it would a later line's.
  bench.check("Undo.cpp/a project's step that changed the ide", [](Rows &rows) {
    for (const auto &[said, lines] :
         std::vector<std::pair<std::string_view, std::vector<std::string_view>>>{
             {"the ide's lines", {"wave", "undo wave", "redo wave"}},
             {"after a step of the ide's",
              {"ide", "wave", "undo wave", "undo ide", "redo ide"}}}) {
      rows.row(std::format("{} -> {}", said, rows.quiet([&] {
        Log log{Level::error, "bench"};
        SandboxFiles files;
        NoProcesses processes;
        AppViews views{files};
        Commands port{log, files, processes};
        Undo undo{files, views, port};
        views.undo = &undo;
        port.look_in(views);
        Editing editing{views};
        port.add("edit <view> <value>...", "edits a view", editing, Primitive::edit);
        std::size_t value = 0;
        std::size_t group = 0; // each line's own, as no person's line came before
        std::string shown;
        for (const std::string_view line : lines) {
          ReplyCall call;
          std::string did(line);
          if (line == "wave" || line == "ide") {
            std::vector<std::string> edits;
            if (line == "wave")
              edits.push_back(std::format("wave: edit wave set a x=0.{}", ++value));
            edits.push_back(
                std::format("ide: edit ide set d1.split ratio=0.{}", ++value));
            undo.begin(edits.front(), line);
            for (const std::string &edit : edits)
              port.send(edit);
            undo.end(Groups{.first = group, .last = group + edits.size() - 1});
            group += edits.size();
            did = joined(edits);
          } else {
            undo.take_back(call, line.substr(5), line.starts_with("redo"));
          }
          shown += std::format("{}{} -> {}; log {}",
                               shown.empty() ? "" : " / ",
                               did,
                               views.shown(),
                               escaped(port.session_lines({})));
        }
        return shown;
      })));
    }
  });

  // A line to the ide that hosts a view in a project, as a script it runs may, is that
  // project's step and keeps the ide whole, so steps of two projects bring the ide back
  // item by item. Undo of the earlier waits on a later one that connected to a node it
  // added or added a node inside it, as taking the node away would leave the ide unable
  // to run, and redo of the later on the earlier, as it does on one that changed the
  // same node of the ide, or the same project, which the refusal names. What no check
  // foresees is refused as the view is built, before anything changes, and the step
  // stays.
  bench.check("Undo.cpp/an app's view two projects' steps changed", [](Rows &rows) {
    const std::vector<std::pair<std::string_view, std::vector<std::string_view>>> cases{
        {"a connection to a node the other added",
         {"wave> ide: add extra and wave: host c1",
          "tri> ide: connect c2 extra d2 and tri: host c2",
          "wave> wave: undo",
          "tri> tri: undo",
          "wave> wave: undo",
          "tri> tri: redo",
          "wave> wave: redo",
          "tri> tri: redo"}},
        {"a node inside a node the other added",
         {"wave> ide: add extra and wave: host c1",
          "tri> ide: add extra.inner and tri: host c2",
          "wave> wave: undo",
          "tri> tri: undo",
          "wave> wave: undo"}},
        {"a connection brought back to a node the other took",
         {"wave> ide: disconnect c1 and wave: host c1",
          "tri> ide: remove d1.tabs and tri: host c2",
          "wave> wave: undo",
          "tri> tri: undo",
          "wave> wave: undo"}},
        {"one node of the ide both changed, which the refusal names",
         {"wave> ide: set menubar x=1 and wave: host c1",
          "tri> ide: set menubar x=2 and tri: host c2",
          "wave> wave: undo",
          "tri> tri: undo",
          "wave> wave: undo"}},
        {"a project both changed, which the refusal names whole",
         {"wave> ide: add extra and wave: host c1",
          "tri> tri: add b and wave: add q",
          "wave> wave: undo",
          "tri> tri: undo",
          "wave> wave: undo"}},
    };
    for (const auto &[said, lines] : cases)
      rows.row(
          std::format("{} -> {}", said, rows.quiet([&] { return run_views(lines); })));
  });

  for (const char *const id : {"Undo.cpp/a save",
                               "Undo.cpp/a remove",
                               "Undo.cpp/a rename",
                               "Undo.cpp/a copy",
                               "Undo.cpp/a folder made"})
    bench.leaves_out(id,
                     "locale",
                     "the messages carry the C library's, in the process's "
                     "language");
}

} // namespace VP::bench
