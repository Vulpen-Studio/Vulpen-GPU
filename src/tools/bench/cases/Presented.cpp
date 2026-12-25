#include "shared/Presented.h"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The library's shared/Presented.h: which project a GUI beside the projects presents, and
// which deck shows which, so the modes, panes, deck and docking parts agree. The views
// are those an ide hosts: its own, two projects, one of which hosts a game, which hosts a
// level.

namespace VP::bench {

namespace {

using worlds::connection;
using worlds::node;

Child child(std::string name) {
  return {.name = name, .file = "/views/" + name + "/view.vlp"};
}

// The views by name, as the parts' view_of finds them, with the start view hosting the
// ide and the projects.
struct Hosted {
  std::map<std::string, View, std::less<>> views;

  Hosted() {
    views["top"] = {.name = "top",
                    .children = {child("ide"), child("wave"), child("game")}};
    views["ide"] = {.name = "ide"};
    views["wave"] = {.name = "wave"};
    views["game"] = {.name = "game", .children = {child("level")}};
    views["level"] = {.name = "level", .children = {child("room")}};
    views["room"] = {.name = "room"};
  }
  const View *operator()(std::string_view name) const {
    const auto found = views.find(name);
    return found == views.end() ? nullptr : &found->second;
  }
};

Node deck(std::string holds, std::string shown) {
  std::vector<Param> params;
  if (!holds.empty())
    params.push_back({std::string(holds_param), std::move(holds)});
  if (!shown.empty())
    params.push_back({std::string(shown_param), std::move(shown)});
  return node("deck", std::move(params));
}

Node member(std::string name, std::string recipe, std::vector<Param> params) {
  Node made = node(std::move(name), std::move(params));
  made.recipe = std::move(recipe);
  return made;
}

// The start view's desk and two projects' desks, game's with no editor, as the desks
// part adds them, each node a line names from outside naming the view its desk is for,
// each editor the files it holds. Wave's editor hands the chain of editors on to the
// start desk's, which keeps the last and hands it on past the desks.
View desks() {
  return {
      .name = "ide",
      .nodes = {member("ide.desks", "desks", {}),
                member("ide.desks.cli", "", {}),
                member("ide.desks.cli.output", "switch", {{"project", ":"}}),
                member("ide.desks.cli.editor",
                       "text-area",
                       {{"text.project", ":"},
                        {"find", "no"},
                        {"text.files", "/views/notes.md"}}),
                member("ide.desks.wave.output", "switch", {{"project", "wave"}}),
                member("ide.desks.wave.editor",
                       "text-area",
                       {{"text.project", "wave"},
                        {"text.files", "/views/wave/Wave.comp,/views/wave/Wave.cpp"}}),
                member("ide.desks.game.output", "switch", {{"project", "game"}}),
                member("ide.palette", "palette", {})},
      .connections = {connection("wave.editors",
                                 "ide.desks.wave.editor.text.editors",
                                 {"ide.desks.cli.editor.text.before"}),
                      connection("editors",
                                 "ide.desks.cli.editor.text.editors",
                                 {"ide.docking.before"})}};
}

// As desks(), but the start view's desk left its editor out, as a hide took it, and
// game's desk has one, which hands the chain on to wave's, the last, which hands it on
// to none.
View left_out() {
  View made = desks();
  std::erase_if(made.nodes,
                [](const Node &each) { return each.name == "ide.desks.cli.editor"; });
  made.nodes.push_back(
      member("ide.desks.game.editor",
             "text-area",
             {{"text.project", "game"}, {"text.files", "/views/game/view.vlp"}}));
  made.connections = {connection("game.editors",
                                 "ide.desks.game.editor.text.editors",
                                 {"ide.desks.wave.editor.text.before"})};
  return made;
}

} // namespace

void cases(Bench &bench) {
  bench.check("Presented.h/shown_by", [](Rows &rows) {
    const std::vector<std::pair<std::string, View>> windows{
        {"none", {}},
        {"a view presented",
         {.connections = {connection(std::string(presenting), "wave:", {"ide.window"})}}},
        {"a node's port named present",
         {.connections = {connection(std::string(presenting), "a.out", {"b.in"})}}},
        {"another connection",
         {.connections = {connection("window", "wave:", {"ide.window"})}}},
        {"two presenting, the first taken",
         {.connections = {connection(std::string(presenting), "wave:", {"a.in"}),
                          connection(std::string(presenting), "game:", {"b.in"})}}}};
    for (const auto &[what, view] : windows)
      rows.row(std::format("{} -> {}", what, escaped(shown_by(view))));
  });

  bench.check("Presented.h/holds", [](Rows &rows) {
    const Hosted hosted;
    for (const auto &[name, current] :
         std::vector<std::pair<std::string, std::string>>{{"game", "game"},
                                                          {"game", "level"},
                                                          {"game", "room"},
                                                          {"wave", "room"},
                                                          {"room", "game"},
                                                          {"gone", "gone"},
                                                          {"gone", "room"},
                                                          {"game", ""},
                                                          {"", ""}})
      rows.row(std::format("{} holds {} -> {}",
                           escaped(name),
                           escaped(current),
                           holds(hosted, name, current)));
  });

  bench.check("Presented.h/projects", [](Rows &rows) {
    const Hosted hosted;
    for (const std::string_view own : {"ide", "wave", "", "gone"}) {
      std::vector<std::string> names;
      for (const Child &each : projects(hosted.views.at("top"), own))
        names.push_back(each.name);
      rows.row(std::format("beside {} -> {}", escaped(own), show(names, rows.names())));
    }
  });

  bench.check("Presented.h/project_of", [](Rows &rows) {
    const Hosted hosted;
    for (const std::string_view current : {"wave", "game", "room", "ide", "gone", ""})
      rows.row(std::format(
          "current {} -> {}",
          escaped(current),
          escaped(project_of(hosted, projects(hosted.views.at("top"), "ide"), current))));
  });

  // The start view as the ide runs: the cli's, an app, hosting the ide, an app beside it,
  // and the projects, so a line addressed to the ide or the start view reaches none.
  const auto apps_beside = [] {
    Hosted hosted;
    hosted.views[""] = {.name = "cli",
                        .file = "/apps/cli/view.vlp",
                        .children = {{.name = "ide", .file = "/apps/ide/view.vlp"},
                                     child("wave"),
                                     child("game")}};
    return hosted;
  };

  bench.check("Presented.h/project_reached", [&](Rows &rows) {
    const Hosted hosted = apps_beside();
    for (const std::string_view view : {"wave", "game", "room", "ide", "", "gone"})
      rows.row(
          std::format("{} -> {}", escaped(view), escaped(project_reached(hosted, view))));
  });

  // The desk each view shows in: a project's holds the views inside it, and an app beside
  // the start view has one of its own, as the ide does while its view is current.
  bench.check("Presented.h/desk_reached", [&](Rows &rows) {
    const Hosted hosted = apps_beside();
    for (const std::string_view view : {"wave", "game", "room", "ide", "", "gone"})
      rows.row(
          std::format("{} -> {}", escaped(view), escaped(desk_reached(hosted, view))));
  });

  // Which view a line about a conversation is for: the one it addresses, a view inside a
  // project too, and one an app's command sends the view lines go to now.
  bench.check("Presented.h/view_about", [&](Rows &rows) {
    FakeCommands commands;
    FakeCall call;
    call.views = apps_beside().views;
    call.command_port = &commands;
    for (const std::string_view addresses : {"", "wave", "room", "ide"})
      for (const std::string_view current : {"", "game", "ide"}) {
        call.addresses = addresses;
        commands.now = current;
        rows.row(std::format("addressed to {}, current {} -> {}",
                             escaped(addresses),
                             escaped(current),
                             escaped(view_about(call))));
      }
  });

  bench.check("Presented.h/desk_line", [](Rows &rows) {
    for (const auto &[project, current] :
         std::vector<std::pair<std::optional<std::string>, std::string>>{
             {std::nullopt, ""},
             {std::nullopt, "wave"},
             {std::string(start_project), ""},
             {std::string(start_project), "wave"},
             {"game", ""},
             {"game", "wave"}})
      rows.row(std::format("project {}, current {} -> {}",
                           project ? escaped(*project) : std::string("none"),
                           escaped(current),
                           escaped(desk_line(project, current, "ai #3"))));
  });

  bench.check("Presented.h/another_project", [&](Rows &rows) {
    const Hosted hosted = apps_beside();
    for (const auto &[project, line] :
         std::vector<std::pair<std::string_view, std::string_view>>{
             {"game", "verify"},
             {"game", "game: verify"},
             {"game", "room: verify"},
             {"game", "wave: verify"},
             {"game", "  wave:   verify"},
             {"game", "wave:\tverify"},
             {"game", "ide: panel focus tree"},
             {"game", ": echo hi"},
             {"game", "gone: verify"},
             {"room", "level: verify"},
             {"game", ""}})
      rows.row(
          std::format("{} sends {} -> {}",
                      project,
                      escaped(line),
                      escaped(another_project(hosted, project, line, "this terminal"))));
  });

  bench.check("Presented.h/desk_holds", [](Rows &rows) {
    const Hosted hosted;
    for (const auto &[project, view] :
         std::vector<std::pair<std::optional<std::string>, std::string>>{
             {std::nullopt, "room"},
             {std::nullopt, ""},
             {std::string(start_project), ""},
             {std::string(start_project), "wave"},
             {"game", "game"},
             {"game", "room"},
             {"game", "wave"},
             {"game", ""},
             {"", ""},
             {"", "wave"}})
      rows.row(std::format("project {}, view {} -> {}",
                           project ? escaped(*project) : std::string("none"),
                           escaped(view),
                           desk_holds(hosted, project, view)));
  });

  bench.check("Presented.h/desk_view", [](Rows &rows) {
    const Hosted hosted;
    for (const auto &[project, current, shown] :
         std::vector<std::tuple<std::optional<std::string>, std::string, std::string>>{
             {std::nullopt, "room", "wave"},
             {std::string(start_project), "", "wave"},
             {std::string(start_project), "wave", ""},
             {std::string(start_project), "wave", "game"},
             {"game", "level", "game"},
             {"game", "wave", "room"},
             {"game", "wave", "wave"},
             {"game", "", ""},
             {"gone", "gone", ""},
             {"", "wave", ""}})
      rows.row(std::format("project {}, current {}, shown {} -> {}",
                           project ? escaped(*project) : std::string("none"),
                           escaped(current),
                           escaped(shown),
                           escaped(desk_view(hosted, project, current, shown))));
  });

  bench.check("Presented.h/desk_node", [](Rows &rows) {
    const Hosted hosted;
    const View ide = desks();
    for (const auto &[named, view] : std::vector<std::pair<std::string, std::string>>{
             {"ide.desks.cli.output", ""},
             {"ide.desks.cli.output", "wave"},
             {"ide.desks.cli.output", "room"},
             {"ide.desks.cli.output", "gone"},
             {"ide.desks.cli.editor.text", "wave"},
             {"ide.desks.cli.editor.text", ""},
             {"ide.desks.cli.editor.text", "game"},
             {"ide.palette", "wave"},
             {"ide.desks.cli", "wave"},
             {"nowhere", "wave"}})
      rows.row(std::format("{}, desk for {} -> {}",
                           escaped(named),
                           escaped(view),
                           escaped(desk_node(hosted, ide, named, view))));
    // The start desk left its editor out: each other desk's stands for the one a line
    // names, and while the start desk shows, none does, never a hidden desk's.
    const View without = left_out();
    for (const auto &[named, view] : std::vector<std::pair<std::string, std::string>>{
             {"ide.desks.cli.editor.text", "wave"},
             {"ide.desks.cli.editor.text", "room"},
             {"ide.desks.cli.editor.text", ""},
             {"ide.desks.cli.editor.text", "gone"},
             {"ide.desks.cli.output", ""}})
      rows.row(std::format("start desk's editor left out, {}, desk for {} -> {}",
                           escaped(named),
                           escaped(view),
                           escaped(desk_node(hosted, without, named, view))));
  });

  // What stands for a desk's node in each desk, as a line names the start desk's: each
  // node of its recipe with its project param as far inside it, or, where the desk named
  // left that kind of panel out, each other desk's node in that place.
  bench.check("Presented.h/desk_members", [](Rows &rows) {
    for (const auto &[what, ide] : std::vector<std::pair<std::string, View>>{
             {"every desk", desks()}, {"start desk's editor left out", left_out()}})
      for (const std::string_view named : {"ide.desks.cli.editor.text",
                                           "ide.desks.cli.editor",
                                           "ide.desks.cli.output",
                                           "ide.desks.wave.editor.text",
                                           "ide.desks.cli.graph.graph",
                                           "ide.desks.cli",
                                           "ide.palette",
                                           "nowhere"}) {
        std::vector<std::string> found;
        desk_members(
            ide,
            named,
            [&](const Node &each, std::string_view inside, const Param &project) {
              found.push_back(
                  std::format("{}{} for {}", each.name, inside, project.value));
            });
        rows.row(
            std::format("{}, {} -> {}", what, escaped(named), show(found, rows.names())));
      }
  });

  bench.check("Presented.h/wanted", [](Rows &rows) {
    const Hosted hosted;
    for (const auto &[current, presented] :
         std::vector<std::pair<std::string, std::string>>{{"room", ""},
                                                          {"room", "wave"},
                                                          {"ide", "wave"},
                                                          {"ide", ""},
                                                          {"", ""},
                                                          {"gone", "game"}})
      rows.row(std::format(
          "current {}, presented {} -> {}",
          escaped(current),
          escaped(presented),
          escaped(wanted(hosted, hosted.views.at("top"), "ide", current, presented))));
    const View alone{.name = "top", .children = {child("ide")}};
    rows.row(std::format("no project beside the ide -> {}",
                         escaped(wanted(hosted, alone, "ide", "ide", ""))));
  });

  bench.check("Presented.h/param_value", [](Rows &rows) {
    const Node held = node("deck", {{"holds", "a,b"}, {"shown", ""}, {"holds", "c"}});
    for (const std::string_view key : {"holds", "shown", "gone", ""})
      rows.row(std::format("{} -> {}", escaped(key), escaped(param_value(held, key))));
  });

  // A param as the lines so far left the view holding it: the node's own, or that of
  // the node using the recipe it is inside, named from it, the closest holding it.
  bench.check("Presented.h/held_param", [](Rows &rows) {
    const View ide = desks();
    for (const auto &[named, key] :
         std::vector<std::pair<std::string_view, std::string_view>>{
             {"ide.desks.wave.editor.text", "files"},
             {"ide.desks.wave.editor", "text.files"},
             {"ide.desks.cli.editor.text", "project"},
             {"ide.desks.cli.editor", "find"},
             {"ide.desks.cli.editor.text", "file"},
             {"ide.desks.wave.editors", "files"},
             {"ide.desks.game.editor.text", "files"},
             {"nowhere", "files"}})
      rows.row(std::format("{} {} -> {}",
                           escaped(named),
                           escaped(key),
                           escaped(held_param(ide, named, key))));
    View inner = desks();
    inner.nodes.push_back(
        node("ide.desks.wave.editor.text", {{"files", "/views/wave/inner.md"}}));
    rows.row(
        std::format("wave's editor's text a node of its own, files -> {}",
                    escaped(held_param(inner, "ide.desks.wave.editor.text", "files"))));
  });

  bench.sweep("Presented.h/split_names", split_names, domain::Word{});
  bench.check("Presented.h/split_names", [](Rows &rows) {
    for (const std::string_view joined : {"a,b",
                                          "a,,b",
                                          ",a,",
                                          "",
                                          ",",
                                          "a b,c",
                                          "a",
                                          "a\\,b,c",
                                          "C:\\x\\y,z",
                                          "a\\\\,b"})
      rows.row(std::format(
          "{} -> {}", escaped(joined), show(split_names(joined), rows.names())));
  });
  bench.sweep("Presented.h/joined_names", joined_names);
  bench.holds("Presented.h/joined_names",
              "split, the names joined are the names, while none is empty or ends in a "
              "backslash",
              [](const std::vector<std::string> &names) {
                return std::ranges::any_of(names,
                                           [](const std::string &name) {
                                             return name.empty() || name.ends_with('\\');
                                           }) ||
                       split_names(joined_names(names)) == names;
              });

  // A copy's number, from the node holding the part's own: none for the first, nor for
  // a project's name ending in digits, nor for a part's own name doing so.
  bench.check("Presented.h/copy_number", [](Rows &rows) {
    for (const std::string_view own : {"ide.desks.cli.graph.graph",
                                       "ide.desks.cli.graph2.graph",
                                       "ide.desks.wave2.graph.graph",
                                       "ide.desks.wave2.terminal12.command-line",
                                       "ide.desks.cli.graph.graph3",
                                       "graph2.graph",
                                       "graph2",
                                       "ide.7.graph",
                                       ".graph",
                                       ""})
      rows.row(std::format("{} -> {}", escaped(own), escaped(copy_number(own))));
  });

  // The desk whose editor lists a file, as open names the start desk's editor, while
  // that desk is not the one shown: the desk shown never counts, nor a name a listed
  // one only begins with.
  bench.check("Presented.h/listed_elsewhere", [](Rows &rows) {
    const Hosted hosted;
    for (const auto &[what, ide] : std::vector<std::pair<std::string, View>>{
             {"every desk", desks()}, {"start desk's editor left out", left_out()}})
      for (const auto &[key, file, view] :
           std::vector<std::tuple<std::string, std::string, std::string>>{
               {"files", "/views/wave/Wave.cpp", ""},
               {"files", "/views/wave/Wave.cpp", "wave"},
               {"files", "/views/wave/Wave.cpp", "room"},
               {"files", "/views/notes.md", "wave"},
               {"files", "/views/notes.md", ""},
               {"files", "/views/game/view.vlp", "room"},
               {"files", "/views/game/view.vlp", "wave"},
               {"files", "/views/wave/Wave", ""},
               {"files", "", "wave"},
               {"file", "/views/notes.md", "wave"}})
        rows.row(std::format(
            "{}, {} lists {}, desk for {} -> {}",
            what,
            escaped(key),
            escaped(file),
            escaped(view),
            show(listed_elsewhere(
                     hosted, ide, "ide.desks.cli.editor.text", key, file, view),
                 rows.names())));
    rows.row(std::format(
        "a node of no desk -> {}",
        show(listed_elsewhere(
                 hosted, desks(), "ide.palette", "files", "/views/notes.md", "wave"),
             rows.names())));
  });

  bench.check("Presented.h/deck_shows", [](Rows &rows) {
    const auto hosts = [](std::string_view name) { return name != "closed"; };
    for (const auto &[held, shown, presented] :
         std::vector<std::tuple<std::string, std::string, std::string>>{
             {"a,b,c", "b", "c"},
             {"a,b,c", "b", "x"},
             {"a,b,c", "", ""},
             {"a,b,c", "x", ""},
             {"closed,b", "closed", ""},
             {"closed,b", "", "closed"},
             {"closed", "", ""},
             {"", "a", "a"},
             {"a,,b", "", ""}})
      rows.row(std::format("holds {}, shown {}, presented {} -> {}",
                           escaped(held),
                           escaped(shown),
                           escaped(presented),
                           escaped(deck_shows(deck(held, shown), presented, hosts))));
  });
}

} // namespace VP::bench
