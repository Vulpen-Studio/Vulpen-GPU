#pragma once

#include "runtime/View.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

namespace {

// Which project a GUI beside the projects presents, and which deck shows which, so the
// modes part, which switches the window to it, the panes part, which connects the
// projects' windows, the deck part, which shows one of those it holds, and the docking
// part, which moves them between decks, agree (RV09).

// "In the body of his flesh through death, to present you holy and unblameable and
// unreproveable in his sight:" Colossians 1:22

// The connection that presents a view, from the window of the view it shows.
constexpr std::string_view presenting = "present";
// The deck part's recipe, and its params: the views it holds, by name, joined by commas,
// in the order its tabs show them, and the one it shows.
constexpr std::string_view deck_recipe = "deck";
constexpr std::string_view holds_param = "holds";
constexpr std::string_view shown_param = "shown";
// The pins part's recipe, which keeps the images a desk's project makes in its output
// panel by the same params, a pin a tab, as graph pin adds them and the docking part
// moves them between output panels.
constexpr std::string_view pins_recipe = "pins";

// The view presented, as the view's connections are; empty for none.
inline std::string_view shown_by(const VP::View &view) {
  const auto made =
      std::ranges::find(view.connections, presenting, &VP::Connection::name);
  return made != view.connections.end() && made->from.view()
             ? std::string_view(made->from.node)
             : std::string_view();
}

// Whether the view named is the current one or holds it, as far down as views host
// views; view_of finds a view by its name.
template <class Find>
bool holds(const Find &view_of, std::string_view name, std::string_view current) {
  if (name == current)
    return true;
  const VP::View *const view = view_of(name);
  return view && std::ranges::any_of(view->children, [&](const VP::Child &child) {
           return holds(view_of, child.name, current);
         });
}

// Whether a desk's part is for a view, as its project param names the view the desk is
// for, : the start view alone: that view or one inside it; with no project, any view. So
// the chains hand a line to a part of the desk shown, the one for the current view.
constexpr std::string_view start_project = ":";
template <class Find>
bool desk_holds(const Find &view_of,
                const std::optional<std::string> &project,
                std::string_view view) {
  if (!project)
    return true;
  const std::string_view top =
      *project == start_project ? std::string_view() : std::string_view(*project);
  return top.empty() ? view.empty() : holds(view_of, top, view);
}

// The refusal of a line for a part the desk shown holds none of, as a desk a replay
// brought back leaves out the kind of panel a hide took before the run ended: a desk's
// lines never act in another, hidden desk, and panel focus of the kind brings one back.
inline std::string desk_left_out(std::string_view what, std::string_view kind) {
  return std::format("the desk shown has no {}, as it left its {} panel out; panel focus "
                     "{} brings one back",
                     what,
                     kind,
                     kind);
}

// The view a desk's part shows: the current one while the desk is for it, else the one
// it shows while the desk is for that, else the view the desk is for; with no project,
// the current one, wherever it is. So a part of a hidden desk keeps its place while
// another desk's view is current. It points into what it is given.
template <class Find>
std::string_view desk_view(const Find &view_of,
                           const std::optional<std::string> &project,
                           std::string_view current,
                           std::string_view shown) {
  if (desk_holds(view_of, project, current))
    return current;
  if (desk_holds(view_of, project, shown))
    return shown;
  return *project == start_project ? std::string_view() : std::string_view(*project);
}

// The node of the desk for a view standing for the one named, a node of a desk as a line
// names one, the start view's desk's: where the view holding them holds desks, each with
// a node of the recipe of the closest node holding the one named, its project param, or
// the param of that name of the node as far inside it as the one named is, as a desk's
// lines give each, naming the view the desk is for, the one of the desk holding the view
// given, as far inside it as the one named is; none while no desk holds it. With no
// desks, as no such node has the param, the one named. So a line naming a desk's node
// acts in the desk for a view, as the chains' last members hand theirs on. A desk's
// node names the view it is for, : the start view, as view list names it, by this param.
constexpr std::string_view project_param = "project";
template <class Find>
std::string desk_node(const Find &view_of,
                      const VP::View &view,
                      std::string_view named,
                      std::string_view desk_view) {
  const VP::Node *holding = nullptr;
  for (const VP::Node &node : view.nodes)
    if (VP::within(named, node.name) &&
        (!holding || node.name.size() > holding->name.size()))
      holding = &node;
  if (!holding)
    return std::string(named);
  const std::string_view inside = named.substr(holding->name.size());
  const std::string key =
      inside.empty() ? std::string(project_param)
                     : std::string(inside.substr(1)) + "." + std::string(project_param);
  bool desks = false;
  for (const VP::Node &node : view.nodes) {
    const VP::Param *const project =
        node.recipe == holding->recipe ? node.param(key) : nullptr;
    desks = desks || project;
    if (project && desk_holds(view_of, std::optional(project->value), desk_view))
      return node.name + std::string(inside);
  }
  return desks ? std::string() : std::string(named);
}

// The projects a GUI presents: the views the start view hosts, but the
// GUI's own, so those beside it, or, run as that view, those it hosts.
inline auto projects(const VP::View &top, std::string_view own) {
  return top.children |
         std::views::filter([own](const VP::Child &child) { return child.name != own; });
}

// The project that is the current view or holds it, so a nested view shows through its
// project; empty while the current view is none of them.
template <class Find, class Projects>
std::string_view
project_of(const Find &view_of, Projects &&projects, std::string_view current) {
  for (const VP::Child &child : projects)
    if (!current.empty() && holds(view_of, child.name, current))
      return child.name;
  return {};
}

// The project to present: the current view's project; else the one presented, while the
// current view is none of them, as the GUI's own or the cli; else the one hosted last, so
// a run hosting projects shows one at once, and so does one whose presented view closed
// as lines went on to a view of none, as a replay of its log, which starts with none
// presented, does too (V08). It points into the views, so it is copied before a line
// replaces them.
template <class Find>
std::string_view wanted(const Find &view_of,
                        const VP::View &top,
                        std::string_view own,
                        std::string_view current,
                        std::string_view presented) {
  auto hosted = projects(top, own);
  const std::string_view project = project_of(view_of, hosted, current);
  if (!project.empty() || !presented.empty())
    return !project.empty() ? project : presented;
  std::string_view newest;
  for (const VP::Child &child : hosted)
    newest = child.name;
  return newest;
}

// A param of a node, as the view holds it; empty for none.
inline std::string_view param_value(const VP::Node &node, std::string_view key) {
  const auto found = std::ranges::find(node.params, key, &VP::Param::key);
  return found == node.params.end() ? std::string_view() : std::string_view(found->value);
}

// The node of a view holding a node's params, as the lines so far left it: the node's
// own, or the node using the recipe it is inside, which holds them named from it, as
// text.file; none once it went, as with its desk.
inline const VP::Node *holding_node(const VP::View &view, std::string_view name) {
  const VP::Node *holding = nullptr;
  for (const VP::Node &node : view.nodes)
    if (VP::within(name, node.name) &&
        (!holding || node.name.size() > holding->name.size()))
      holding = &node;
  return holding;
}

// A param of a node as the lines so far left the view holding it, as holding_node finds
// it, so a line reads what the lines before it in its frame set, before the node binds
// again; empty for none.
inline std::string_view
held_param(const VP::View &view, std::string_view name, std::string_view key) {
  const VP::Node *const holding = holding_node(view, name);
  if (!holding)
    return {};
  if (holding->name.size() == name.size())
    return param_value(*holding, key);
  return param_value(*holding,
                     std::format("{}.{}", name.substr(holding->name.size() + 1), key));
}

// The names a param joins by commas, in order, none empty.
inline std::vector<std::string> split_names(std::string_view joined) {
  std::vector<std::string> names;
  for (const auto word : std::views::split(joined, ','))
    if (!std::ranges::empty(word))
      names.emplace_back(word.begin(), word.end());
  return names;
}

inline std::string joined_names(const std::vector<std::string> &names) {
  std::string text;
  for (const std::string &name : names)
    text += (text.empty() ? "" : ",") + name;
  return text;
}

// The view of the desk whose node of the recipe the one named is in, as far inside it as
// the one named is, lists the value in its param of the key given, as an editor names
// the files it holds in its files param, while that desk is not the one shown, the one
// for the view given; none for none. So a line sees as it is typed what another desk's
// node holds, as open a file, which is open in one editor at a time (A01).
template <class Find>
std::optional<std::string> listed_elsewhere(const Find &view_of,
                                            const VP::View &view,
                                            std::string_view named,
                                            std::string_view key,
                                            std::string_view value,
                                            std::string_view desk_view) {
  const VP::Node *holding = nullptr;
  for (const VP::Node &node : view.nodes)
    if (VP::within(named, node.name) &&
        (!holding || node.name.size() > holding->name.size()))
      holding = &node;
  if (!holding)
    return std::nullopt;
  const std::string_view inside = named.substr(holding->name.size());
  const std::string prefix =
      inside.empty() ? std::string() : std::string(inside.substr(1)) + ".";
  for (const VP::Node &node : view.nodes) {
    const VP::Param *const project = node.recipe == holding->recipe
                                         ? node.param(prefix + std::string(project_param))
                                         : nullptr;
    const VP::Param *const listed =
        project ? node.param(prefix + std::string(key)) : nullptr;
    if (!listed || desk_holds(view_of, std::optional(project->value), desk_view))
      continue;
    const std::vector<std::string> values = split_names(listed->value);
    if (std::ranges::find(values, value) != values.end())
      return project->value;
  }
  return std::nullopt;
}

// Why a file another desk's editor holds is not opened here, naming that desk and the
// line that goes there, so the person closes it there first.
inline std::string open_elsewhere(std::string_view path, std::string_view project) {
  const bool start = project == start_project;
  return std::format("{} is open in {}; close it there first: view switch{} goes there",
                     std::filesystem::path(path)
                         .lexically_proximate(std::filesystem::current_path())
                         .generic_string(),
                     start ? std::string("the start view's desk")
                           : std::format("{}'s desk", project),
                     start ? std::string() : " " + std::string(project));
}

// The view a deck shows of those it holds that hosts takes: the one presented while it
// holds that one, else the one its shown param names, else the first; empty for none.
template <class Hosts>
std::string
deck_shows(const VP::Node &deck, std::string_view presented, const Hosts &hosts) {
  const std::vector<std::string> held = split_names(param_value(deck, holds_param));
  const auto has = [&](std::string_view name) {
    return !name.empty() && hosts(name) && std::ranges::find(held, name) != held.end();
  };
  if (has(presented))
    return std::string(presented);
  if (const std::string_view shown = param_value(deck, shown_param); has(shown))
    return std::string(shown);
  const auto first = std::ranges::find_if(held, hosts);
  return first == held.end() ? std::string() : *first;
}

} // namespace
