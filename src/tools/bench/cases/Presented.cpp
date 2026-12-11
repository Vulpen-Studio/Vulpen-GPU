#include "shared/Presented.h"

#include "tools/bench/Bench.h"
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
    const auto member =
        [](std::string name, std::string recipe, std::vector<Param> params) {
          Node made = node(std::move(name), std::move(params));
          made.recipe = std::move(recipe);
          return made;
        };
    // The start view's desk and two projects' desks, game's with no editor, as the desks
    // part adds them, each node a line names from outside naming the view its desk is
    // for.
    const View ide{
        .name = "ide",
        .nodes = {
            member("ide.desks", "desks", {}),
            member("ide.desks.cli", "", {}),
            member("ide.desks.cli.output", "switch", {{"project", ":"}}),
            member("ide.desks.cli.editor",
                   "text-area",
                   {{"text.project", ":"}, {"find", "no"}}),
            member("ide.desks.wave.output", "switch", {{"project", "wave"}}),
            member("ide.desks.wave.editor", "text-area", {{"text.project", "wave"}}),
            member("ide.desks.game.output", "switch", {{"project", "game"}}),
            member("ide.palette", "palette", {})}};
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

  bench.sweep("Presented.h/split_names", split_names, domain::Word{});
  bench.check("Presented.h/split_names", [](Rows &rows) {
    for (const std::string_view joined : {"a,b", "a,,b", ",a,", "", ",", "a b,c", "a"})
      rows.row(std::format(
          "{} -> {}", escaped(joined), show(split_names(joined), rows.names())));
  });
  bench.sweep("Presented.h/joined_names", joined_names);
  bench.holds(
      "Presented.h/joined_names",
      "split, the names joined are the names, while none is empty or holds a comma",
      [](const std::vector<std::string> &names) {
        return std::ranges::any_of(names,
                                   [](const std::string &name) {
                                     return name.empty() ||
                                            name.find(',') != std::string::npos;
                                   }) ||
               split_names(joined_names(names)) == names;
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
