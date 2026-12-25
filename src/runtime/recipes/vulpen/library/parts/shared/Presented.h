#pragma once

#include "runtime/Text.h"
#include "runtime/View.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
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

// The member of a chain its lines act on, of the desk shown, the one for the current
// view, as a desk's panels never answer for another desk: the one named by what is
// wanted, the focus and then the focus it had last, as named finds it; else the desk's
// first, as a desk shows before any of its members had the keys, so a line sent as it
// shows, as a script's in its first frame, acts where a person looks; null while the desk
// shown holds none, as it left that panel out, which the commands needing one refuse.
template <class Member, class Named, class Find>
Member *chain_target(const std::vector<Member *> &chain,
                     const Named &named,
                     std::initializer_list<std::string_view> wanted,
                     const Find &view_of,
                     std::string_view current) {
  const auto shown = [&](const Member &member) {
    return desk_holds(view_of, member.project(), current);
  };
  for (const std::string_view each : wanted)
    if (Member *const member = named(each); member && shown(*member))
      return member;
  for (Member *const member : chain)
    if (shown(*member))
      return member;
  return nullptr;
}

// The view whose desk shows the one named: the view the start view hosts that it is or is
// inside, an app too; empty for the start view and for a view none hosts.
template <class Find>
std::string_view desk_reached(const Find &view_of, std::string_view view) {
  const VP::View *const top = view_of(std::string_view());
  if (top && !view.empty())
    for (const VP::Child &child : top->children)
      if (holds(view_of, child.name, view))
        return child.name;
  return {};
}

// The project a line addressed to the view reaches: one the start view hosts and the
// view is or is inside, but an app, as the ide is, whose manifest sits in the folder of
// apps beside the start view's; empty for the start view, an app or a view none hosts.
template <class Find>
std::string_view project_reached(const Find &view_of, std::string_view view) {
  const VP::View *const top = view_of(std::string_view());
  if (!top || view.empty())
    return {};
  const auto apps = [](const std::filesystem::path &file) {
    return std::filesystem::absolute(file).lexically_normal().parent_path().parent_path();
  };
  for (const VP::Child &child : top->children)
    if (apps(child.file) != apps(top->file) && holds(view_of, child.name, view))
      return child.name;
  return {};
}

// The name a line addresses the call's view by, looked for among those the host given
// hosts, as the start view does all; empty for the start view.
template <class Call> std::string addressed_name(const Call &call, const VP::View *host) {
  if (host)
    for (const VP::Child &child : host->children) {
      const VP::View *const view = call.view(child.name);
      if (view == &call.view())
        return child.name;
      if (std::string inside = addressed_name(call, view); !inside.empty())
        return inside;
    }
  return {};
}

// The view a conversation's line is about, by its name, empty for the start view: the one
// it addresses, but for a line that a command of an app sends, as a key bound in the ide
// does, the one lines go to now, as an app holds no conversation while another's desk
// shows.
template <class Call> std::string view_about(Call &call) {
  const auto view_of = [&](std::string_view name) { return call.view(name); };
  std::string named = addressed_name(call, view_of({}));
  return named.empty() || !project_reached(view_of, named).empty()
             ? named
             : std::string(call.commands().current());
}

// A conversation's line as a terminal of a desk sends it, whichever desk shows: to the
// view its desk is for, as its project param names it, : the start view, since a
// conversation stays in the desk it began in; by one of no desk, to the view lines go to.
inline std::string desk_line(const std::optional<std::string> &project,
                             std::string_view current,
                             std::string_view line) {
  const std::string_view view = !project                    ? current
                                : *project == start_project ? std::string_view()
                                                            : std::string_view(*project);
  return !project && view.empty() ? std::string(line) : std::format("{}: {}", view, line);
}

// The refusal of a line a project's terminal or conversation, as from names it, sends to
// another project: they run their project's lines and those of none, as the engine's,
// an app's and the start view's, and another project's run in that project's own desk,
// which a person has open for it. Empty for a line that may run.
template <class Find>
std::string another_project(const Find &view_of,
                            std::string_view project,
                            std::string_view line,
                            std::string_view from) {
  const std::vector<std::string_view> words = VP::words_in(line);
  if (words.empty() || !words.front().ends_with(':'))
    return {};
  const std::string_view word = words.front();
  const std::string_view other =
      project_reached(view_of, word.substr(0, word.size() - 1));
  if (other.empty() || other == project_reached(view_of, project))
    return {};
  return std::format("{} is {}'s, so `{}` runs in {}'s desk; `view switch {}` goes there",
                     from,
                     project,
                     VP::trim(line),
                     other,
                     other);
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

// The param naming the kind of panel an app shows a content part in, as the ide's editor
// panel holds its text, which the part's lines and tabs name, as desk_left_out, and
// which the docking part keeps on the copies it adds. A part the app names no kind goes
// by its own recipe's name: the kinds of panel are the app's words, never a library
// part's (RV07).
constexpr std::string_view kind_param = "kind";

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

// A desk's node names the view its desk is for, : the start view, as view list names it,
// by this param, as a desk's lines give each.
constexpr std::string_view project_param = "project";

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

// The param a terminal keeps its own folder in, absolute, as cd typed in it moves it.
constexpr std::string_view prompt_param = "folder";

// The folder a terminal's prompt shows, absolute, from which the lines typed in it count
// their relative paths, as a shell's do: the one its folder param names, a path with a
// blank in quotes, else the folder of the view lines go to, by its name, view_of finding
// it; none, where vulpen started, for the start view, which shows no folder. So the
// terminal, the graph's cd and the menus handing it lines agree where it is.
template <class Find>
std::filesystem::path
prompt_folder(std::string_view own, std::string_view current, const Find &view_of) {
  if (!own.empty())
    return std::filesystem::path(VP::unquoted(own));
  const VP::View *const view = current.empty() ? nullptr : view_of(current);
  return view ? view->file.parent_path() : std::filesystem::path();
}

// The node standing for a desk's node in each desk, as a line names one, the start
// desk's: each node using the recipe of the closest node holding the one named, which has
// its project param as far inside it as the one named is; or, where the desk named left
// that kind of panel out, so the closest node holding it is the desk's own, each node in
// that place of another desk. Each comes with what of the name lies inside
// it, as .text, and the param naming the view its desk is for. Nothing comes where no
// desk holds one, as in a view with no desks.
template <class Each>
void desk_members(const VP::View &view, std::string_view named, const Each &each) {
  const VP::Node *const holding = holding_node(view, named);
  if (!holding)
    return;
  const auto key = [](std::string_view inside) {
    return inside.empty() ? std::string(project_param)
                          : std::format("{}.{}", inside.substr(1), project_param);
  };
  std::string_view inside = named.substr(holding->name.size());
  bool found = false;
  for (const VP::Node &node : view.nodes)
    if (const VP::Param *const project =
            node.recipe == holding->recipe ? node.param(key(inside)) : nullptr) {
      found = true;
      each(node, inside, *project);
    }
  // The desk's own node holds the one named, as ide.desks.cli holds .editor.text, its
  // editor left out: each node of that name in another desk, as ide.desks.x.editor, with
  // its .text.
  const std::size_t desks_end = holding->name.rfind('.');
  if (found || !holding->recipe.empty() || inside.empty() ||
      desks_end == std::string::npos)
    return;
  const std::string_view desks = std::string_view(holding->name).substr(0, desks_end);
  const std::size_t node_end = std::min(inside.find('.', 1), inside.size());
  const std::string_view node_name = inside.substr(0, node_end);
  inside = inside.substr(node_end);
  for (const VP::Node &node : view.nodes) {
    const std::string_view name = node.name;
    if (name.size() > desks.size() + node_name.size() + 1 && name.starts_with(desks) &&
        name[desks.size()] == '.' && name.ends_with(node_name) &&
        name.find('.', desks.size() + 1) == name.size() - node_name.size())
      if (const VP::Param *const project = node.param(key(inside)))
        each(node, inside, *project);
  }
}

// The node of the desk for a view standing for the one named, as desk_members finds them;
// empty while no desk holds it, as the desk for the view left that kind of panel out.
// With no desks, the one named. So a line naming a desk's node acts in the desk for a
// view, as the chains' last members hand theirs on.
template <class Find>
std::string desk_node(const Find &view_of,
                      const VP::View &view,
                      std::string_view named,
                      std::string_view desk_view) {
  bool desks = false;
  std::string found;
  desk_members(
      view,
      named,
      [&](const VP::Node &node, std::string_view inside, const VP::Param &project) {
        desks = true;
        if (found.empty() && desk_holds(view_of, std::optional(project.value), desk_view))
          found = node.name + std::string(inside);
      });
  return desks ? found : std::string(named);
}

// A comma inside a name, as a folder named a,b holds, goes as \, in a param that joins
// names by commas, so it reads back as one name. Only the comma: a backslash stays as it
// is, as Windows' paths hold them, so a name ending in one reads apart wrong when another
// follows it.
constexpr std::string_view comma_in_name = "\\,";

// The names a param joins by commas, in order, none empty.
inline std::vector<std::string> split_names(std::string_view joined) {
  std::vector<std::string> names;
  std::string name;
  for (std::size_t at = 0; at <= joined.size(); ++at)
    if (at == joined.size() || joined[at] == ',') {
      if (!name.empty())
        names.push_back(std::exchange(name, {}));
    } else if (joined.substr(at).starts_with(comma_in_name)) {
      name += ',';
      ++at;
    } else
      name += joined[at];
  return names;
}

inline std::string joined_names(const std::vector<std::string> &names) {
  std::string text;
  for (const std::string &name : names) {
    if (!text.empty())
      text += ',';
    for (const char each : name)
      if (each == ',')
        text += comma_in_name;
      else
        text += each;
  }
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
  std::optional<std::string> desk;
  desk_members(
      view,
      named,
      [&](const VP::Node &node, std::string_view inside, const VP::Param &project) {
        const VP::Param *const listed =
            node.param(inside.empty() ? std::string(key)
                                      : std::format("{}.{}", inside.substr(1), key));
        if (desk || !listed ||
            desk_holds(view_of, std::optional(project.value), desk_view))
          return;
        const std::vector<std::string> values = split_names(listed->value);
        if (std::ranges::find(values, value) != values.end())
          desk = project.value;
      });
  return desk;
}

// The number of a copy a split or a plus added, as the docking numbers the node holding
// a part's own, ide.graph2 of ide.graph2.graph; empty for the first. A tab names its
// copy by it, so two showing one place still read apart.
inline std::string_view copy_number(std::string_view own) {
  const std::size_t dot = own.rfind('.');
  if (dot == std::string_view::npos)
    return {};
  const std::string_view host = own.substr(0, dot);
  const std::string_view last = host.substr(host.rfind('.') + 1);
  return last.substr(std::min(last.find_last_not_of("0123456789") + 1, last.size()));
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
