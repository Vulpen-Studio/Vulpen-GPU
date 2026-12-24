// The docking part's operator. It runs past 800 lines (CPP12), as a class in the unnamed
// namespace, so that two copies of the part never clash, keeps its methods to one file:
// the panels' moves, hides, stacks and editors all read the docks it seats.
#include "contracts/Dockings.h"
#include "contracts/Editors.h"
#include "contracts/Font.h"
#include "contracts/Graphs.h"
#include "contracts/Item.h"
#include "contracts/Place.h"
#include "contracts/Rect.h"
#include "contracts/Seats.h"
#include "contracts/Terminals.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Chains.h"
#include "shared/Connections.h"
#include "shared/Halves.h"
#include "shared/Panels.h"
#include "shared/Presented.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Then they willingly received him into the ship: and immediately the ship was at the
// land whither they went." John 6:21

// The inner nodes of the dock and panel components that take the Rect they lay out at
// their area (Halves.h): a dock's split, which divides it, and a panel's bar, which cuts
// the panel's tab strip off its top.
constexpr std::string_view split_node = ".split";
constexpr std::string_view bar_node = ".bar";
// Where a panel's strip, and a dock's split, take the font's metrics.
constexpr std::string_view font_port = "font";
// What lists the panels of a kind the desk shown holds several of, as the menubar's
// button for them sends it.
constexpr std::string_view list_usage = "panel list";
constexpr std::size_t list_cells = 4; // the list's width past its longest label, in cells
constexpr std::uint64_t shut_cooks =
    4; // after a press shut a list, its button's line came
// The sides a panel moves to, and into a panel, which then holds both under one strip of
// their tabs; and the share of a dock's room the one moved takes, half beside a panel
// and a quarter beside a dock: as the node following the pointer shows a drop (Seats.h).
using VP_VIEW::edge_share;
using VP_VIEW::even;
using VP_VIEW::middle;
using VP_VIEW::sides;
// The least share of the desk a panel seated beside another leaves of one it covers in
// part: one it would leave less moves past it whole, so none is left a sliver.
constexpr float least_left = 1.0f / 16;
// The ports a panel takes its content's room and tabs at, and the nodes of a stack: its
// switch, which hands one content the room, and its tabs, which joins theirs.
constexpr std::string_view rest_port = "rest";
constexpr std::string_view tabs_node = ".tabs";
constexpr std::string_view hit_node = ".hit";
constexpr std::string_view items_port = "items";
constexpr std::string_view tabs_port = "tabs";
constexpr std::string_view switch_node = ".switch";
constexpr std::string_view switch_tabs_node = ".tabs";
// A stack's param, the half its switch shows, as the switch's shown param sets it.
constexpr std::string_view shown_switch = "switch.shown";
// The recipes a move adds: a stack for a panel holding two contents, a panel for one torn
// out of a stack, and a dock to seat it.
constexpr std::string_view stack_recipe = "stack";
constexpr std::string_view panel_recipe = "panel";
constexpr std::string_view dock_recipe = "dock";
// The recipe of a bar, which between a docking's area and what it seats leaves a side of
// that room free, as the seams the desks are framed by.
constexpr std::string_view bar_recipe = "bar";
// An editor's param naming the file it shows.
constexpr std::string_view file_param = "file";
// The previews drawing pins a move added, in an output panel of their own, as a pin's
// tab dragged out goes into, named for the output panel's kind; and the half of the
// switch the desk's own pins stand in that shows the project.
constexpr std::string_view previews_recipe = "previews";
constexpr std::string_view previews_port = "previews";
constexpr std::string_view project_half = "first";
// The port an editor's text nodes chain by, the editors they hand on, as the text part
// names it; the one taking the editors before is Chains.h's.
constexpr std::string_view editors_port = "editors";
// So too a graph's and a terminal's, and the port a graph hands where it is to the
// terminal whose prompt shows it, which pairs them.
constexpr std::string_view graphs_port = "graphs";
constexpr std::string_view terminals_port = "terminals";
constexpr std::string_view place_port = "place";
// And a docking's, as a desk each holds one: the last of their chain answers the panel
// commands.
constexpr std::string_view dockings_port = "dockings";
// The most graphs a desk seats, or a view without desks, as splits add them: a few
// compare, more crowd.
constexpr std::size_t most_graphs = 10;
// So too the terminals, as splits and chats moved out add them; and the param naming the
// conversations a terminal holds a tab of.
constexpr std::size_t most_terminals = 10;
constexpr std::string_view chats_param = "chats";
// The command-line's param saying where it is, and its word for a terminal a dragged
// tab went into, which holds conversations' tabs alone, so a tab is never in two places.
constexpr std::string_view on_param = "on";
constexpr std::string_view chats_alone = "chats";
constexpr std::string_view on_window = "window";
// The param naming the conversation a terminal's own tab talks in, which goes with it.
constexpr std::string_view own_param = "own";
// A find bar's param naming the node it finds in, as the find-bar component's
// command-line takes it, by which a copy takes a find bar of its own.
constexpr std::string_view host_param = "command-line.host";
// The keys part's, whose focus names the node the panel framed holds.
constexpr std::string_view typed_port = "typed";
// The line that shows a terminal's own tab, which a terminal given the keys by a press on
// its panel's button shows, as its own tab's press sends panel focus.
constexpr std::string_view own_tab_line = "type begin";
// An image file's param, the switch whose other half shows its preview, so a preview
// beside the manifest's deck keeps their panel showing, as its file param holds a file.
constexpr std::string_view switch_param = "switch";
// A panel's close mark, in the cells at the end of its tab strip that its tabs leave
// free, as the panel component's list param end does, which a press hides the panel by;
// and before it, on a panel taking a new tab of its kind, its plus, which adds one.
constexpr std::uint32_t close_cells = 2;

using VP_VIEW::Seated;

// A dock's split as the docks lay it out: where its area is, the whole its ratio counts
// in, a desk's room, or its area, its axis and its ratio, and so its seam, which a drag
// moves.
struct Seam {
  std::string split;
  VP_VIEW::Rect area;
  VP_VIEW::Rect whole;
  glm::length_t along = 0;
  float ratio = 0.0f;
  bool counts_whole = false; // its whole connected
};

// The dock's split seating a node, by the node its area endpoint names, as ide.top.split
// or ide.editor-panel.bar: which half, and the dock's ratio, which a dock that gives none
// takes as halving.
struct Seating {
  std::string split;
  std::size_t half = 0;
  float ratio = 0.0f;

  // Whether the ratio gives a half no room: 0 the first, 1 the second.
  bool gives_none(std::size_t of) const {
    return of == 0 ? ratio <= 0.0f : ratio >= 1.0f;
  }
};

template <class T> T number(std::string_view text) {
  T value{};
  std::from_chars(text.data(), text.data() + text.size(), value);
  return value;
}

// The node of that name in a view; null for none.
const VP::Node *node_in(const VP::View &view, std::string_view name) {
  const auto found = std::ranges::find(view.nodes, name, &VP::Node::name);
  return found == view.nodes.end() ? nullptr : &*found;
}

// What a panel holds: the ports its room goes to, and the port its tabs come from, as a
// stack's half holds a content too.
struct Content {
  std::vector<VP::Endpoint> area;
  VP::Endpoint tabs;
};

// The connection that hands a node's area its Rect; null for none.
const VP::Connection *feeding(const VP::View &view, std::string_view node) {
  return connection_into(view, node, area_port);
}

const VP::Connection *named(const VP::View &view, std::string_view name) {
  const auto found = std::ranges::find(view.connections, name, &VP::Connection::name);
  return found == view.connections.end() ? nullptr : &*found;
}

// As the view the lines so far left holds it, so a line before the first frame finds it
// too; none for a node no dock's split seats.
std::optional<Seating> seating_of(const VP::View &view, std::string_view seated) {
  const VP::Connection *const into = feeding(view, seated);
  if (!into || !into->from.node.ends_with(split_node))
    return std::nullopt;
  Seating seating{.split = into->from.node,
                  .half = into->from.port == half_ports[0] ? 0u : 1u,
                  .ratio = 0.5f};
  const std::string_view dock =
      std::string_view(seating.split).substr(0, seating.split.size() - split_node.size());
  const auto node = std::ranges::find(view.nodes, dock, &VP::Node::name);
  if (node != view.nodes.end())
    if (const std::string_view ratio = param_value(*node, "split.ratio"); !ratio.empty())
      seating.ratio = number<float>(ratio);
  return seating;
}

// A dock's split as the view the lines so far left holds it, as written, its dock's
// split.axis and split.ratio, or as it runs, its own; none for a node no dock's split.
std::optional<Cut> cut_written(const VP::View &view, std::string_view node) {
  if (!node.ends_with(split_node))
    return std::nullopt;
  const std::string_view ratio = held_param(view, node, "ratio");
  return Cut{.along = held_param(view, node, "axis") == "y" ? 1 : 0,
             .ratio = ratio.empty() ? even : number<float>(ratio)};
}

// A seat's place along an axis before a move and after it, each once every panel shows,
// and what a rescale moves: the ratios lines set, and those docks keep while they give a
// half none, as a hide or a maximize keeps them.
struct Rescale {
  glm::length_t along = 0;
  std::pair<float, float> was, now;
  std::vector<std::pair<std::string, float>> lines, kept;
  std::vector<std::string> panels; // each the seat holds, whose kept place moves too

  // A ratio in the place it had moved to the same share of the place it has, in the
  // steps param set keeps.
  float moved(float ratio) const {
    return std::round((now.first + (ratio - was.first) * (now.second - now.first) /
                                       (was.second - was.first)) *
                      ratio_steps) /
           ratio_steps;
  }

  // As moved, never 0 or 1, which would hide a half.
  float scaled(float ratio) const {
    const float step = 1.0f / ratio_steps;
    return std::clamp(moved(ratio), step, 1.0f - step);
  }
};

// Each seam along the axis of the splits a seat holds, counting in the whole, moved in
// proportion; a dock giving a half none keeps its ratio, and the one it kept, by its
// split in kept, moves so, so its half shows in proportion again (F-366). A hidden half's
// splits too, and each panel listed, as the place a hide kept for it moves so too.
// Depth bounds a view whose connections would cycle.
void rescaled(const VP::View &view,
              std::string_view seat,
              const std::map<std::string, float, std::less<>> &kept,
              Rescale &rescale,
              std::size_t depth = 0) {
  if (seat.ends_with(bar_node))
    rescale.panels.emplace_back(seat.substr(0, seat.size() - bar_node.size()));
  const std::optional<Cut> cut = cut_written(view, seat);
  if (!cut || depth > view.connections.size())
    return;
  if (cut->along == rescale.along && connected(view, seat, whole_port)) {
    const auto held = kept.find(seat);
    if (cut->ratio > 0.0f && cut->ratio < 1.0f) {
      if (const float ratio = rescale.scaled(cut->ratio); ratio != cut->ratio)
        rescale.lines.emplace_back(seat, ratio);
    } else if (held != kept.end() && held->second > 0.0f && held->second < 1.0f) {
      rescale.kept.emplace_back(seat, rescale.scaled(held->second));
    }
  }
  for (const std::string_view half : half_ports)
    if (const VP::Connection *const seats = connection_from(view, seat, half))
      for (const VP::Endpoint &to : seats->to)
        if (to.port == area_port)
          rescaled(view, to.node, kept, rescale, depth + 1);
}

// Whether a dock above a seat gives its half none, as a hide or a maximize does.
bool hidden(const VP::View &view, std::string_view seat) {
  for (std::optional<Seating> seating = seating_of(view, seat); seating;
       seating = seating_of(view, seating->split))
    if (seating->gives_none(seating->half))
      return true;
  return false;
}

// The first panel a seat holds, its first halves first, whose show shows the seat;
// none for a seat holding none.
std::string
first_panel(const VP::View &view, std::string_view seat, std::size_t depth = 0) {
  if (seat.ends_with(bar_node))
    return std::string(seat.substr(0, seat.size() - bar_node.size()));
  for (const std::string_view half : half_ports)
    if (const VP::Connection *const seats = connection_from(view, seat, half);
        seats && depth <= view.connections.size())
      for (const VP::Endpoint &to : seats->to)
        if (std::string panel = to.port == area_port
                                    ? first_panel(view, to.node, depth + 1)
                                    : std::string();
            !panel.empty())
          return panel;
  return {};
}

// Every panel a seat holds, its first halves first, hidden or not. Depth bounds a view
// whose connections would cycle.
void panels_in(const VP::View &view,
               std::string_view seat,
               std::vector<std::string> &panels,
               std::size_t depth = 0) {
  if (seat.ends_with(bar_node)) {
    panels.emplace_back(seat.substr(0, seat.size() - bar_node.size()));
    return;
  }
  for (const std::string_view half : half_ports)
    if (const VP::Connection *const seats = connection_from(view, seat, half);
        seats && depth <= view.connections.size())
      for (const VP::Endpoint &to : seats->to)
        if (to.port == area_port)
          panels_in(view, to.node, panels, depth + 1);
}

// The panels a seat holds that a dock above them hides, as a line before a show reads
// them, so the fit after it knows which it gave room again.
std::vector<std::string> hidden_in(const VP::View &view, std::string_view seat) {
  std::vector<std::string> panels;
  panels_in(view, seat, panels);
  std::erase_if(panels, [&](const std::string &panel) {
    return !hidden(view, panel + std::string(bar_node));
  });
  return panels;
}

// The splits from the desk down to each panel, whose dividers bound it: all a fit after
// a show, a restore or a move of those panels may move, never another panel's (F-366).
std::vector<std::string> ways_of(const VP::View &view,
                                 std::span<const std::string> panels) {
  std::vector<std::string> splits;
  for (const std::string &panel : panels)
    for (std::optional<Seating> seating = seating_of(view, panel + std::string(bar_node));
         seating;
         seating = seating_of(view, seating->split))
      if (std::ranges::find(splits, seating->split) == splits.end())
        splits.push_back(seating->split);
  return splits;
}

// A room for a line that runs before any frame handed one, so large that a seam takes
// no share of it a ratio keeps, where pushes move seams as shares alone (fit).
const VP_VIEW::Rect shares_room{.offset = {0, 0}, .extent = {1u << 20, 1u << 20}};

// A dock's split's ratio set in a view, as param set sets it, in the node holding the
// split's params, so what reads that view next finds it.
void set_ratio(VP::View &view, std::string_view split, float ratio) {
  VP::Node *holding = nullptr;
  for (VP::Node &node : view.nodes)
    if (VP::within(split, node.name) &&
        (!holding || node.name.size() > holding->name.size()))
      holding = &node;
  if (!holding)
    return;
  const std::string key =
      holding->name.size() == split.size()
          ? std::string("ratio")
          : std::format("{}.ratio", split.substr(holding->name.size() + 1));
  const std::string value = std::format("{:.3f}", ratio);
  if (const auto found = std::ranges::find(holding->params, key, &VP::Param::key);
      found != holding->params.end())
    found->value = value;
  else
    holding->params.push_back({.key = key, .value = value});
}

// What a panel holds: what its bar's rest feeds and what feeds its tabs.
std::optional<Content> content_of(const VP::View &view, std::string_view panel) {
  const std::string bar = std::string(panel) + std::string(bar_node);
  const VP::Connection *const room = connection_from(view, bar, rest_port);
  const VP::Connection *const tabs =
      connection_into(view, std::string(panel) + std::string(tabs_node), items_port);
  if (!room || !tabs)
    return std::nullopt;
  return Content{.area = room->to, .tabs = tabs->from};
}

// What a stack's half holds: what its switch's half feeds, but the stack's own tabs, and
// what feeds its tabs.
std::optional<Content>
half_of(const VP::View &view, std::string_view stack, std::size_t half) {
  const std::string tabs_of = std::string(stack) + std::string(switch_tabs_node);
  const VP::Connection *const room = connection_from(
      view, std::string(stack) + std::string(switch_node), half_ports[half]);
  const VP::Connection *const tabs =
      connection_into(view, tabs_of, std::format("{}-{}", half_ports[half], tabs_port));
  if (!room || !tabs)
    return std::nullopt;
  Content content{.area = room->to, .tabs = tabs->from};
  std::erase_if(content.area, [&](const VP::Endpoint &to) { return to.node == tabs_of; });
  return content;
}

// The stack a panel's room goes to, by its switch; empty for none.
std::string stack_of(const VP::View &view, const Content &held) {
  const std::string_view node = held.area.front().node;
  if (!node.ends_with(switch_node))
    return {};
  const std::string stack(node.substr(0, node.size() - switch_node.size()));
  const auto found = std::ranges::find(view.nodes, stack, &VP::Node::name);
  return found != view.nodes.end() && found->recipe == stack_recipe ? stack
                                                                    : std::string();
}

// The panel whose room a node takes, through what hands the room on, as a find bar's rest
// and a stack's switch, and each stack it is in with the half holding it, innermost
// first; none for a node no panel's room reaches. A node a panel holds follows it through
// moves, as its panel may go. A panel is a node using the panel recipe, which the view
// says with its recipes unfolded too, so the bar inside a graph-editor is no panel's.
struct Holder {
  std::string panel;
  std::vector<std::pair<std::string, std::size_t>> halves;
};

std::optional<Holder> holder_of(const VP::View &view, std::string_view node) {
  Holder holder;
  for (std::string at(node);;) {
    const VP::Connection *const into = feeding(view, at);
    if (!into)
      return std::nullopt;
    const std::string &from = into->from.node;
    if (from.ends_with(bar_node) && into->from.port == rest_port) {
      std::string panel = from.substr(0, from.size() - bar_node.size());
      const auto owner = std::ranges::find(view.nodes, panel, &VP::Node::name);
      if (owner != view.nodes.end() && owner->recipe == panel_recipe) {
        holder.panel = std::move(panel);
        return holder;
      }
    }
    const std::string stack = from.substr(0, from.size() - switch_node.size());
    const auto found = std::ranges::find(view.nodes, stack, &VP::Node::name);
    if (from.ends_with(switch_node) && found != view.nodes.end() &&
        found->recipe == stack_recipe)
      holder.halves.emplace_back(stack, into->from.port == half_ports[0] ? 0 : 1);
    at = from;
  }
}

// The panel holding a node that is no panel, as a desk, and each stack it is in, by
// where its room comes in from outside it, as a desk's from the stack it sits in, past
// the panels inside it; none for a panel or a node no panel's room reaches.
std::optional<Holder> holding(const VP::View &view, std::string_view node) {
  const VP::Node *const own = node_in(view, node);
  if (!own || own->recipe == panel_recipe)
    return std::nullopt;
  for (const VP::Connection &connection : view.connections)
    if (!VP::within(connection.from.node, node))
      for (const VP::Endpoint &to : connection.to)
        if (to.port == area_port && VP::within(to.node, node))
          return holder_of(view, to.node);
  return std::nullopt;
}

// The panel holding a node in the view as it runs, each recipe unfolded, where a
// component's nodes hand rooms and ports on inside it: the one its room reaches, as the
// graph's in a graph-editor, or for a node no room reaches, as an image-file part or the
// relations part a graph shows a folder from, the first holding a node it feeds.
std::optional<Holder> holder_unfolded(const VP::View &unfolded, std::string_view node) {
  if (std::optional<Holder> holder = holder_of(unfolded, node))
    return holder;
  for (const VP::Connection &connection : unfolded.connections)
    if (connection.from.node == node)
      for (const VP::Endpoint &to : connection.to)
        if (std::optional<Holder> holder = holder_of(unfolded, to.node))
          return holder;
  return std::nullopt;
}

// The panel holding a node, as a tab's x names it: by the view the docking sits in, else,
// where the line addressed that view, by it as it runs, so a graph behind its find bar
// counts too.
std::optional<Holder>
holder_named(VP::Call &call, const VP::View &view, std::string_view node) {
  std::optional<Holder> holder = holder_of(view, node);
  if (!holder && &call.view() == &view)
    holder = holder_unfolded(call.unfolded(), node);
  return holder;
}

// The node a node is part of, past the node given, where a docking sits: terminal for
// ide.terminal.command-line past ide, and for ide.desks.cli.terminal.command-line past
// ide.desks.cli; past the view's top node for a node not inside the one given.
std::string_view top_of(std::string_view parent, std::string_view node) {
  std::string_view inside = node;
  if (node.size() > parent.size() && node.starts_with(parent) &&
      node[parent.size()] == '.')
    inside.remove_prefix(parent.size() + 1);
  else if (const std::size_t dot = node.find('.'); dot != std::string_view::npos)
    inside.remove_prefix(dot + 1);
  return inside.substr(0, inside.find('.'));
}

// The nodes inside a node, and each connection reaching one of them, as the view lists
// them: the panels a docking that lines added, as a desk's, takes as its own.
VP::View inside_of(const VP::View &view, std::string_view parent) {
  const std::string own = std::string(parent) + ".";
  const auto in = [&](std::string_view node) { return node.starts_with(own); };
  VP::View inside{.name = view.name, .file = view.file};
  for (const VP::Node &node : view.nodes)
    if (in(node.name))
      inside.nodes.push_back(node);
  for (const VP::Connection &connection : view.connections)
    if (in(connection.from.node) ||
        std::ranges::any_of(connection.to,
                            [&](const VP::Endpoint &to) { return in(to.node); }))
      inside.connections.push_back(connection);
  return inside;
}

// The node a node is inside, as ide of ide.editor-panel; empty at the top.
std::string_view parent_of(std::string_view node) {
  return node.substr(0, std::min(node.rfind('.'), node.size()));
}

// The node name wanted, or with a number after it while a node has it; given an end, the
// number goes before it, as ide.output2-panel.
std::string
free_node(const VP::View &view, std::string_view wanted, std::string_view end = {}) {
  std::string name = std::format("{}{}", wanted, end);
  for (std::size_t count = 2;
       std::ranges::find(view.nodes, name, &VP::Node::name) != view.nodes.end();
       ++count)
    name = std::format("{}{}{}", wanted, count, end);
  return name;
}

// A connection named for what it seats, as the manifest's own are, past the last dot.
std::string_view short_name(std::string_view node) {
  return node.substr(node.rfind('.') + 1);
}

// What a panel is, as its button names it but for the number a second one of a kind
// takes: editor of ide.editor2-panel.
std::string_view kind_of(std::string_view panel) {
  std::string_view kind = short_name(panel);
  if (kind.ends_with(panel_suffix))
    kind.remove_suffix(panel_suffix.size());
  while (!kind.empty() && kind.back() >= '0' && kind.back() <= '9')
    kind.remove_suffix(1);
  return kind;
}

// The kind of panel a chain's contents sit in, as the last of the chain says it, by its
// app's word: the docking's rules for the chain hold for the panels of that kind, as an
// editor's unsaved files keep its panel, a terminal's panel shows its own tab, and panel
// close takes the chain's copies with it. Empty for no chain.
template <class Chain> std::string_view kind_of_chain(const Chain *chain) {
  return chain && !chain->empty() ? chain->back()->kind() : std::string_view();
}

// Whether kinds joined so, as a stack holding graph, terminal, name the one given.
bool has_kind(std::string_view kinds, std::string_view kind) {
  while (!kinds.empty()) {
    const std::size_t comma = std::min(kinds.find(", "), kinds.size());
    if (kinds.substr(0, comma) == kind)
      return true;
    kinds.remove_prefix(std::min(comma + 2, kinds.size()));
  }
  return false;
}

// Whether a node of the view is a dock, which seats a panel or a dock in each half.
bool dock_named(const VP::View &view, std::string_view name) {
  const auto node = std::ranges::find(view.nodes, name, &VP::Node::name);
  return node != view.nodes.end() && node->recipe == dock_recipe;
}

// The node a dock's half hands what it seats its Rect at: a dock's split, or a panel's
// bar.
std::string seat_of(const VP::View &view, std::string_view seated) {
  return std::string(seated) +
         std::string(dock_named(view, seated) ? split_node : bar_node);
}

// What a dock's half seats, by the node it hands the Rect: a panel by its bar, or a dock
// by its split.
std::string seated_by(std::string_view node) {
  for (const std::string_view seat : {bar_node, split_node})
    if (node.ends_with(seat))
      return std::string(node.substr(0, node.size() - seat.size()));
  return std::string(node);
}

// The share of its room a dock's first half takes once a panel moved beside a target at a
// side: half beside a panel, and beside a dock, every panel it seats, edge_share for the
// panel.
float ratio_beside(const VP::View &view, std::string_view target, std::string_view side) {
  if (!dock_named(view, target))
    return even;
  return side == "left" || side == "top" ? edge_share : 1.0f - edge_share;
}

// The share of its room a panel moved beside takes, as a line's last word gives it: more
// than 0 and less than 1, and only beside, as a move into a middle makes no dock. Kept
// within the thousandths param set writes, so a share under one never hides a half, as
// 0.0004 written 0.000 would (F-366).
float share_of(std::string_view word, std::string_view side) {
  float share = 0.0f;
  const auto [end, error] =
      std::from_chars(word.data(), word.data() + word.size(), share);
  if (error != std::errc() || end != word.data() + word.size() || !(share > 0.0f) ||
      !(share < 1.0f))
    throw std::runtime_error(std::format(
        "share {}: a number more than 0 and less than 1, the room the one moved takes",
        word));
  if (side == middle)
    throw std::runtime_error(
        std::format("a share {} goes beside, left, right, top or bottom: a move into the "
                    "middle makes no dock to share",
                    word));
  return std::clamp(share, 1.0f / ratio_steps, 1.0f - 1.0f / ratio_steps);
}

// A kind of panel and the buttons of those of it, as the menubar shows them.
using Kinds = std::vector<std::pair<std::string, VP_VIEW::Items>>;

// Moves, hides, shows and maximizes the panels of its own view, each as edits of the
// docks that seat them in the view's manifest: one log group, which a save keeps and a
// replay rebuilds (V08). It finds where each panel and its strip show, from its area,
// which its host also hands the outermost dock. A docking inside a node inside the
// view's top node, as a desk's, which lines add with its panels, seats the panels inside
// that node, which it names them from; what adds that node brings them back, as a desk's
// desk.log does. Dockings chain as graphs do, one a desk: the last registers the panel
// commands and hands each line to the docking seating the panel it names, or for a kind
// or none, to the one holding the keys, and its buttons are theirs. It hands out its
// seats (RV11): a docking-pointer part follows the pointer over them and sends what a
// press or drag changes as a person's line, so undo takes each back as one step, while a
// maximize, which hides the others only for a while, stays a plain line, as where a
// person looks; and a docking-marks part draws what marks them. Of the pointer it
// follows itself only a seam held, which moves its panels as it goes, and a press, which
// shuts its list.
class Docking final : public VP::Operator, public VP_VIEW::Docking {
  void bind(VP::Bind &node) override {
    ++_binds;
    const std::string name = node.name();
    const VP::View &view = node.view();
    // The dockings before it come through its before, and it hands them on with itself;
    // the last, whose dockings no docking's before takes, registers the commands.
    _head = chain_next(view, name, dockings_port).empty();
    _before = connected(view, name, before_port)
                  ? &node.input<VP_VIEW::Dockings>(before_port)
                  : nullptr;
    _dockings = &node.output<VP_VIEW::Dockings>(dockings_port);
    *_dockings = _before ? *_before : VP_VIEW::Dockings{};
    _dockings->push_back(this);
    _editors = connected(view, name, editors_port)
                   ? &node.input<VP_VIEW::Editors>(editors_port)
                   : nullptr;
    _graphs = connected(view, name, graphs_port)
                  ? &node.input<VP_VIEW::Graphs>(graphs_port)
                  : nullptr;
    _terminals = connected(view, name, terminals_port)
                     ? &node.input<VP_VIEW::Terminals>(terminals_port)
                     : nullptr;
    _typed = connected(view, name, typed_port) ? &node.input<VP_VIEW::Typed>(typed_port)
                                               : nullptr;
    if (_head)
      register_commands(node);
    _manifest = view.file.string();
    _manifest_file = node.file(_manifest);
    _buttons = &node.output<VP_VIEW::Items>("buttons");
    _list = &node.output<VP_VIEW::Items>("list");
    _name = node.name();
    _parent = parent_of(_name);
    _view = node.view_name();
    // Its own panels, nested, are those the node it sits in held as it first bound, as
    // the lines adding them left them, which no manifest holds; the view as it runs is
    // in the form the file port hands a manifest in. A rebind later keeps them.
    if (nested() && !_written_read) {
      _written = inside_of(view, _parent);
      _written_read = true;
    }
    if (nested() && node.sets(copies_param))
      for (const std::string &copy : split_names(node.param<std::string>(copies_param))) {
        const std::string named = std::format("{}.{}", _parent, copy);
        std::erase_if(_written.nodes,
                      [&](const VP::Node &held) { return VP::within(held.name, named); });
      }
    _kinds = node.sets(kinds_param) ? split_names(node.param<std::string>(kinds_param))
                                    : std::vector<std::string>();
    follow_panels(view,
                  node.sets(panels_param)
                      ? split_names(node.param<std::string>(panels_param))
                      : _kinds);
    _area = &node.input<VP_VIEW::Rect>("area");
    _font = &node.input<VP_VIEW::Metrics>(font_port);
    _seats = &node.output<VP_VIEW::Seats>("seats"); // which its next cook lays out
    _laid_out.reset(); // a rebuild may have moved every panel
    _swept = false;    // and changed what a deck holds
    _slid.reset();     // its ratio set, as the drag let go of it sent it
    _framed_for.reset();
  }

  // The panel commands, which only the last of the dockings registers, for every docking
  // it was handed and itself.
  void register_commands(VP::Bind &node) {
    _move = node.command("panel move <node> <node> <value> [<value>]",
                         "moves a panel beside another, at its left, right, top or "
                         "bottom, or beside a dock, every panel it seats, in a quarter "
                         "of its room, or merges it into one of its kind, middle, every "
                         "tab it holds going there: a terminal or pins a split added "
                         "hand theirs to the terminal or pins there and go, and any "
                         "other joins it in a stack; at an edge, of a panel holding "
                         "several, the one it shows, beside itself too, which splits it "
                         "in two; beside itself, a graph's panel splits off a copy of "
                         "the graph; of a terminal showing a conversation's tab, as ai "
                         "#3, that tab alone, into a panel "
                         "beside that holds conversations' tabs alone and closes once "
                         "it holds none, and of one showing its own tab a terminal "
                         "more, which takes the keys, as cli new adds one; of an "
                         "output panel showing a pin, that pin, into one of its own "
                         "beside; of a deck, the view it shows, which keeps its pane; "
                         "beside itself, an output panel showing its project alone, or "
                         "its one pin, gets an empty one beside it, which graph pin "
                         "fills; into its own middle, as its plus, a panel gets a new "
                         "tab: a graph's a copy, a terminal's a new conversation's, as "
                         "ai /new starts one, an "
                         "editor's a file with no name yet, an "
                         "output panel empty pins; given a node a panel holds, as a "
                         "desk, moves that node, out of its stack too, shown or not, "
                         "and as the target, means that panel; a last word more than 0 "
                         "and less than 1 is the share of the room the one moved takes "
                         "beside, as hosted.log's lines give a desk's");
    _lines = node.command("panel lines <node>",
                          "answers the panel move lines that put what the panels beside "
                          "a panel hold where it is now, from that panel holding it all, "
                          "naming only what they hold, as hosted.log keeps the desks "
                          "beside each other for the next start; given a node a panel "
                          "holds, as a desk, means that panel and keeps that node where "
                          "it is; one saying so when nothing is beside it");
    _grab = node.command("panel move grab <node>",
                         "the pointer takes the node a panel holds while the left button "
                         "is held, as a project tab dragged off the menubar gives it its "
                         "desk: letting go moves the node where a drag drops a panel; "
                         "answers nothing, as a drag sends it");
    _hide = node.command("panel hide <node>",
                         "gives a panel no room, its dock's ratio leaving its half none, "
                         "or the dock's own when nothing beside it shows; given a node a "
                         "panel holds, as a tab's x names it, takes that tab: a "
                         "terminal's own tab leaves its strip while conversations' tabs "
                         "stay beside it, a graph or a terminal goes while another of "
                         "its desk stays, and pins a plus added beside others go; else "
                         "the panel holding it hides, but for a desk, which panel move "
                         "moves and view switch shows; what a panel holds lives on "
                         "hidden, changes and all, so panel show brings it back as it "
                         "was");
    _close = node.command("panel close <node>",
                          "lets a graph or a terminal go, alone, while another of its "
                          "desk stays, or a copy a split or a plus added, an editor's "
                          "handing its files on, changes and all; given a panel its "
                          "desk's lines add holding the last of its kind, lets the kind "
                          "go from its desk, every panel of the kind with its nodes and "
                          "copies, so they cost nothing, as a desk come without it, "
                          "panel show of it, or its button, bringing the kind back from "
                          "the desk's lines; a node named never takes its kind; not "
                          "while an editor of the kind holds changes");
    _close_force = node.command("panel close force <node>",
                                "lets a kind go as panel close does, dropping the "
                                "changes its editors hold");
    _show =
        node.command("panel show <node>",
                     "gives a panel hidden its room again, as its docks' ratios were "
                     "before it hid, or halved; given a node a panel holds, as "
                     "ide.desks.cli.output, or one handing it a port, as "
                     "ide.desks.cli.preview-file, the panel holding it now, its tab "
                     "in front, but for a desk, which view switch shows; a panel of a "
                     "kind its desk came without, back from the desk's lines");
    _maximize = node.command("panel maximize <node>",
                             "gives a panel the docks' whole room, the others none, or, "
                             "given it already, the others the room they had; a "
                             "panel of a kind its desk let go, back from the desk's "
                             "lines, which a second maximize gives the room");
    _focus =
        node.command("panel focus <value>",
                     "gives the keys to a panel of a kind, as its button names it "
                     "without a number, terminal, graph, editor or output, or to "
                     "the panel named, showing it if it hides, or the panel holding "
                     "a node named, as a terminal's own tab names its own; again, to "
                     "the next of that kind, so a key bound to it goes round them; a "
                     "terminal shows its own tab, and again its next tab, a "
                     "conversation's, before the next terminal; a kind its desk came "
                     "without comes back");
    _list_command =
        node.command("panel list <value>",
                     "lists the panels of a kind the desk shown holds several of, as "
                     "terminal, a graph or a terminal named for where it is, as "
                     "terminal - wave, below the menubar where the pointer is, as the "
                     "pointer "
                     "coming onto that kind's button lists them: a press on one shows "
                     "or hides it, as its own button would, and a press anywhere, or "
                     "the pointer going away, shuts the list");
  }

  // The kinds its panels param names, all its kinds param does while it names none: a
  // kind gained since the bind before shows once a panel of it is seated, and the nodes
  // that come inside its node, at that bind or the next, as the lines adding the kind
  // back add them, are its own, as those its desk came with, not ones it added.
  void follow_panels(const VP::View &view, std::vector<std::string> panels) {
    if (_binds > 1)
      for (const std::string &kind : panels)
        if (std::ranges::find(_panels, kind) == _panels.end()) {
          if (std::ranges::find(_gained, kind) == _gained.end())
            _gained.push_back(kind);
          // No node comes for one whose panels stand, as a show right after its close
          // kept them (F-402).
          if (left_out(view, kind))
            _gaining = 2;
        }
    _panels = std::move(panels);
    if (!nested() || !_written_read)
      return;
    const std::string own = _parent + ".";
    std::vector<std::string> inside;
    for (const VP::Node &node : view.nodes)
      if (node.name.starts_with(own))
        inside.push_back(node.name);
    if (_gaining > 0 && take_new(view, inside))
      _gaining = 0;
    else if (_gaining > 0)
      --_gaining;
    _inside = std::move(inside);
  }

  // The nodes inside its node new since the bind before join its own, and its own
  // connections are each reaching a node inside its node now; whether any came.
  bool take_new(const VP::View &view, std::span<const std::string> inside) {
    bool taken = false;
    for (const std::string &name : inside)
      if (std::ranges::find(_inside, name) == _inside.end() && !node_in(_written, name)) {
        _written.nodes.push_back(*node_in(view, name));
        taken = true;
      }
    if (taken)
      _written.connections = inside_of(view, _parent).connections;
    return taken;
  }

  void cook(VP::Cook &frame) override {
    ++_cooks;
    const glm::uvec2 cell = _font->font.cell;
    if (_area->extent.x > 0 && _area->extent.y > 0) {
      _room = *_area;
      // As the lines so far left the view, which the frame may run only after: of the
      // panels a fit waited for, those a later line hid again or took away are left out,
      // so no seam moves for them, and the rest answer the last line that asked, at once
      // (fit, F-366). Whatever waited is taken here, so none of it meets a later fit.
      Fitting due = std::exchange(_due, {});
      const VP::Asked asked = std::exchange(_due_asked, {});
      if (const VP::View *written = frame.view(_view); written && !due.panels.empty()) {
        const auto gone = [&](const std::string &panel) {
          const std::string bar = panel + std::string(bar_node);
          return !seating_of(*written, bar) || hidden(*written, bar);
        };
        std::erase_if(due.panels, gone);
        std::vector<std::string> lines;
        if (!due.panels.empty())
          for (const auto &[split, ratio] : fitted(*written, due))
            lines.push_back(
                std::format("{}: param set {} ratio {:.3f}", _view, split, ratio));
        if (!lines.empty())
          frame.commands().send_answering(asked, lines);
      }
    }
    if (const Laid laid{_area->offset, _area->extent, cell}; _laid_out != laid) {
      _laid_out = laid;
      seat_all(frame.view(), cell);
      find_divider(frame.view(), cell);
      read_manifest(frame);
      follow_shown(frame);
      give_empty_none(frame);
      show_gained(frame);
    }
    if (_head) {
      hand_buttons();
      follow_list(cell); // before this frame's press, which the list's hit takes first
    }
    for (const VP::Event &event : frame.input().events())
      follow(frame, event, cell);
    // The focus a docking part first finds, after a start or a rebuild of it, is where
    // the desk's replay left it: recorded only, so no terminal's own tab is shown for it.
    // A focus that moves afterwards is a person's, and its terminal shows its own tab.
    if (_typed && _typed->focus != _focus_seen) {
      const bool moved = _focus_known;
      _focus_known = true;
      _focus_seen = _typed->focus;
      if (moved)
        front_terminal(frame);
    }
    if (_showing && _binds > _showing->binds)
      frame.commands().send(std::exchange(_showing, std::nullopt)->line);
    if (_fronting && _typed && _typed->focus != _fronting->from) {
      if (_typed->focus == _fronting->reader)
        frame.commands().send(_fronting->line);
      _fronting.reset();
    }
    sweep(frame);
    hand_out(frame, cell);
  }

  // A panel whose content the docking part added, an editor or a deck, goes once that
  // content held a tab and holds none, as its last file closed or its last view closed or
  // left, by panel hide, which takes it: the last tab closed closes the panel; a deck
  // brought back holding none of the projects it held, as they came back not, goes too.
  // The manifest's own editor and deck hide so, while each is all its panel holds, the
  // deck once a preview beside it holds no file either. A file an editor comes to show,
  // opened rather than left by a close, shows its panel again, as a person who opens a
  // file looks at it. An editor's files are read each frame, without allocating; a
  // deck's views and a preview's file change only with an edit, so they are read after
  // a rebuild. Never while its own node goes, as with its desk as its project closes,
  // whose editor's files go to another desk: what it would hide goes with it.
  void sweep(VP::Cook &frame) {
    const VP::View *const now = frame.view(_view);
    if (!_written_read || !now ||
        std::ranges::none_of(now->nodes,
                             [&](const VP::Node &n) { return n.name == _name; }))
      return;
    if (_editors)
      for (const VP_VIEW::Editor *editor : *_editors) {
        if (!owns(editor->name()))
          continue; // another desk's, which its own docking sweeps
        const std::size_t count = editor->count();
        const std::string_view shown = editor->shown();
        const auto had = _editors_seen.find(editor->name());
        const bool seen = had != _editors_seen.end();
        const bool emptied = seen && count == 0 && had->second.count > 0;
        const bool opened = seen && !shown.empty() && shown != had->second.shown &&
                            count >= had->second.count;
        if (!seen || had->second.count != count || had->second.shown != shown)
          _editors_seen[editor->name()] = {count, std::string(shown)};
        // A copy panel close took hands its files on as it goes, emptied with no panel
        // left to hide. Read again: a hide before it here edited the view, replacing
        // the one now points into.
        const VP::View *const current = frame.view(_view);
        if (emptied && current && node_in(*current, parent_of(editor->name())) &&
            (editor != _editors->back() || alone(frame.view(), editor->name())))
          hide_holding(frame, editor->name());
        else if (opened)
          frame.commands().send(std::format("{}: panel show {}", _view, editor->name()));
      }
    // A terminal holding conversations' tabs alone closes as its last tab goes, closed,
    // moved back or gone on in another desk, nothing of it being left to show, while
    // another terminal of its desk stays; the last shows its own tab again.
    if (_terminals)
      for (const VP_VIEW::Terminal *terminal : *_terminals) {
        if (!owns(terminal->name()))
          continue;
        // Read again: a send above, for an editor or a terminal, replaced the view.
        const VP::View *const current = frame.view(_view);
        const bool holding = current && !terminal->chats_in(*current).empty();
        if (std::exchange(_terminals_seen[terminal->name()], holding) && !holding &&
            current && holds_chats_alone(*current, *terminal))
          frame.commands().send(
              spare(terminal->name())
                  ? std::format("{}: panel close {}", _view, terminal->name())
                  : std::format("{}: param set {} {} {}",
                                _view,
                                terminal->name(),
                                on_param,
                                on_window));
      }
    if (!std::exchange(_swept, true)) {
      forget_gone(frame.view());
      fold_emptied(frame);
      std::vector<std::string> emptied;
      std::vector<std::string> unpinned;
      std::vector<std::string> previewed;
      for (const VP::Node &node : frame.view().nodes) {
        if (!owns(node.name))
          continue; // another docking's, as a desk's, which it sweeps
        // Pins of their own panel, which a move added, go once their last pin does; added
        // empty, as beside an output panel itself or by its plus, only once they held
        // one.
        if (node.recipe == pins_recipe && _written_read &&
            !node_in(_written, node.name)) {
          const bool holding = !param_value(node, holds_param).empty();
          if (std::exchange(_pins_seen[node.name], holding) && !holding)
            unpinned.push_back(node.name);
        }
        if (node.recipe != deck_recipe)
          continue;
        const bool own = node_in(_written, node.name);
        const bool preview = own && previews(frame.view(), node.name);
        const bool holding =
            preview || !held(frame.view(), *frame.view(""), node.name).empty();
        const DeckSeen was = std::exchange(_decks_seen[node.name], {holding, preview});
        if ((!holding && was.holding && (!own || alone(frame.view(), node.name))) ||
            (!own && param_value(node, holds_param).empty()))
          emptied.push_back(node.name);
        else if (preview && !was.preview)
          previewed.push_back(node.name);
      }
      // Pins by their own name, as their tab's close mark names them: in a stack beside
      // the output's switch, as a plus adds them, they go alone, not the panel.
      for (const std::string &pins : unpinned)
        frame.commands().send(std::format("{}: panel hide {}", _view, pins));
      for (const std::string &deck : emptied)
        hide_holding(frame, deck);
      for (const std::string &deck : previewed)
        frame.commands().send(std::format("{}: panel show {}", _view, deck));
    }
  }

  // What a node held when last seen is forgotten once the node goes, so one a later line
  // adds under its name, as free_node gives the lowest free, starts unseen, not emptied.
  void forget_gone(const VP::View &view) {
    const auto gone = [&](const auto &seen) { return !node_in(view, seen.first); };
    std::erase_if(_pins_seen, gone);
    std::erase_if(_decks_seen, gone);
    std::erase_if(_terminals_seen, gone);
  }

  // A stack one of whose halves holds nothing any more, as a desk's nodes went with its
  // project, folds: what the other half holds takes the stack's place, its room and its
  // tabs, as a stack in a stack's half does too. A half's room reaching only what went
  // is read as gone, so no fold names a node that went.
  void fold_emptied(VP::Cook &frame) {
    const VP::View &view = frame.view();
    std::vector<std::string> lines;
    for (const VP::Node &node : view.nodes) {
      if (node.recipe != stack_recipe || !owns(node.name))
        continue;
      std::array<std::optional<Content>, 2> held{half_of(view, node.name, 0),
                                                 half_of(view, node.name, 1)};
      for (std::optional<Content> &half : held)
        if (half && half->area.empty())
          half.reset();
      const VP::Connection *const room =
          feeding(view, node.name + std::string(switch_node));
      const VP::Connection *const tabs =
          connection_from(view, node.name + std::string(switch_tabs_node), tabs_port);
      if (held[0].has_value() == held[1].has_value() || !room || !tabs)
        continue;
      const Content &staying = held[0] ? *held[0] : *held[1];
      lines.push_back(std::format("node remove keep {}", node.name));
      std::string line = std::format("connect {} {}", room->name, room->from.text());
      for (const VP::Endpoint &to : staying.area)
        line += ' ' + to.text();
      lines.push_back(std::move(line));
      line = std::format("connect {} {}", tabs->name, staying.tabs.text());
      for (const VP::Endpoint &to : tabs->to)
        line += ' ' + to.text();
      lines.push_back(std::move(line));
    }
    for (const std::string &line : lines)
      frame.commands().send(std::format("{}: {}", _view, line));
  }

  // panel hide of the panel whose content holds the node.
  void hide_holding(VP::Cook &frame, std::string_view node) {
    const auto holding = std::ranges::find_if(_seated, [&](const Seated &seated) {
      return holds(frame.view(), seated.panel, node);
    });
    if (holding != _seated.end())
      frame.commands().send(std::format("{}: panel hide {}", _view, holding->panel));
  }

  // Whether a node is all its panel holds, in no stack beside another content.
  static bool alone(const VP::View &view, std::string_view node) {
    const std::optional<Holder> holder = holder_of(view, node);
    return holder && holder->halves.empty();
  }

  // Whether a node in the other half of the switch handing a content its room holds a
  // file there, as an image file's preview names its switch and its file.
  static bool previews(const VP::View &view, std::string_view content) {
    const VP::Connection *const room = feeding(view, content);
    return room && std::ranges::any_of(view.nodes, [&](const VP::Node &node) {
             return param_value(node, switch_param) == room->from.node &&
                    !param_value(node, file_param).empty();
           });
  }

  // The view as its manifest writes it, which tells the manifest's panels from those
  // added since, read again once the manifest changed, as view save writes it, at the
  // first frame and as the panels change. Whether it could be read; a manifest with a
  // mistake is named.
  bool read_manifest(VP::Cook &frame) {
    if (const std::optional<std::string> mistake = read_written(frame.files()))
      frame.log(VP::Level::warn, *mistake);
    return _written_read;
  }

  // The mistake that kept the manifest from reading; none once it read. A command reads
  // it too, as a line before the first frame comes before it. A nested docking's own
  // panels are read once, as it first binds.
  std::optional<std::string> read_written(VP::FilePort &files) {
    if (nested())
      return std::nullopt;
    const std::string_view text = files.text(_manifest_file);
    if (_written_read && text == _written_text)
      return std::nullopt;
    try {
      _written = files.manifest(_manifest);
      _written_text = text;
      _written_read = true;
      return std::nullopt;
    } catch (const std::runtime_error &mistake) {
      _written_read = false;
      return mistake.what();
    }
  }

  // The bar its area is the rest of, when that bar parts its strip from the rest by a
  // seam, which a drag hides the bar by and shows it again: the seam, just above the
  // area, the bar's size now, in rows, and the size it showed at last, into its seats;
  // from the view as it runs, the bar's own node holding its params. The docking seating
  // the desks finds the menubar's, as its area is that bar's rest.
  void find_divider(const VP::View &view, glm::uvec2 cell) {
    VP_VIEW::Parting &parting = _seats->parting;
    parting = {};
    const VP::Connection *const root = feeding(view, _name);
    if (!root || root->from.port != rest_port || !root->from.node.ends_with(bar_node))
      return;
    const auto node = std::ranges::find(view.nodes, root->from.node, &VP::Node::name);
    if (node == view.nodes.end() || param_value(*node, "seam") != "yes")
      return;
    const std::string_view size = param_value(*node, "size");
    parting.rows = size.empty() ? 1u : number<std::uint32_t>(size);
    if (parting.rows != 0)
      _shown_size = parting.rows;
    parting.shown_rows = _shown_size;
    parting.bar = root->from.node;
    parting.seam = {
        .offset = _area->offset - glm::ivec2(0, seam_width),
        .extent = {_area->extent.x,
                   _area->extent.x == 0 ? 0u : static_cast<std::uint32_t>(seam_width)}};
    parting.strip = strip_length(parting.rows, cell);
    parting.shown = strip_length(_shown_size, cell);
  }

  // How long a bar's strip of so many rows is, as the bar lays it out.
  static std::int32_t strip_length(std::uint32_t rows, glm::uvec2 cell) {
    return static_cast<std::int32_t>(bar_length(rows, cell.y, ~0u));
  }

  // Where a panel's close mark is: the cells at the end of its strip; none while the
  // strip has no room.
  static VP_VIEW::Rect close_of(const VP_VIEW::Rect &strip, glm::uvec2 cell) {
    const std::uint32_t wide = close_cells * cell.x;
    if (strip.extent.y == 0 || strip.extent.x < wide)
      return {};
    return {.offset = strip.offset +
                      glm::ivec2(static_cast<std::int32_t>(strip.extent.x - wide), 0),
            .extent = {wide, strip.extent.y}};
  }

  // The plus of a panel taking a new tab of its kind, in the cells before its close
  // mark's; none for one taking none, or with no room for both.
  static VP_VIEW::Rect plus_of(const VP_VIEW::Rect &strip, glm::uvec2 cell, bool adds) {
    VP_VIEW::Rect plus = close_of(strip, cell);
    if (!adds || strip.extent.x < 2 * plus.extent.x)
      return {};
    plus.offset.x -= static_cast<std::int32_t>(plus.extent.x);
    return plus;
  }

  // What the node following the pointer and the one drawing over its panels read beside
  // its seats and the seams between them, which seat_all hands out as it lays them out,
  // and the seam above the area, which find_divider does: the area and the cell, the
  // panel holding the node in focus, whether its list shows, the node a line gave the
  // pointer, and how often it cooked (RV11).
  void hand_out(VP::Cook &frame, glm::uvec2 cell) {
    _seats->area = *_area;
    _seats->cell = cell;
    _seats->framed = focused(frame.view());
    _seats->listing = !_list->empty();
    _seats->grab = _given;
    _seats->cooks = _cooks;
  }

  // The connection handing on the room its seats sit in: its area's own, or, past each
  // bar that leaves a side of that room free, as the seams framing the desks, the last
  // one's rest; and, given where to, that room's Rect, each bar's rest of it. A panel's
  // own bar, named for its panel, is a seat, no frame. None for a docking with no area.
  const VP::Connection *room_of(const VP::View &view,
                                VP_VIEW::Rect *area = nullptr,
                                glm::uvec2 cell = {}) const {
    const VP::Connection *room = feeding(view, _name);
    for (std::size_t past = 0; room && past < view.nodes.size(); ++past) {
      const VP::Node *framing = nullptr;
      for (const VP::Endpoint &to : room->to)
        if (const VP::Node *const node = node_in(view, to.node);
            node && to.port == area_port && node->recipe == bar_recipe &&
            !to.node.ends_with(bar_node))
          framing = node;
      const VP::Connection *const rest =
          framing ? connection_from(view, framing->name, rest_port) : nullptr;
      if (!rest)
        break;
      if (area)
        *area = rest_of(*framing, *area, cell);
      room = rest;
    }
    return room;
  }

  // What a bar leaves of an area as its rest, as the bar part lays it out (RV09): past
  // its strip, size text cells along its edge's axis, a size under 1 that share of a
  // one-cell bar, and past a seam's width where it parts the two; by its params, or the
  // bar recipe's own where it sets none. A size that is no count, which the bar itself
  // refuses, is none here, since a cast of it is undefined.
  static VP_VIEW::Rect rest_of(const VP::Node &bar, VP_VIEW::Rect area, glm::uvec2 cell) {
    const std::string_view edge = param_value(bar, "edge");
    const std::string_view written = param_value(bar, "size");
    const glm::length_t along = edge == "left" || edge == "right" ? 0 : 1;
    const float asked = written.empty() ? 1.0f : number<float>(written);
    const float size = asked >= 0.0f ? asked : 0.0f;
    const std::uint32_t whole = area.extent[along];
    const std::uint32_t one = bar_length(1, cell[along], whole);
    const std::uint32_t length =
        size < 1.0f
            ? std::min(
                  whole,
                  static_cast<std::uint32_t>(std::lround(size * static_cast<float>(one))))
            : bar_length(size >= 4294967296.0f ? ~0u : static_cast<std::uint32_t>(size),
                         cell[along],
                         whole);
    const std::uint32_t parted =
        param_value(bar, "seam") == "yes"
            ? std::min(whole - length, static_cast<std::uint32_t>(seam_width))
            : 0u;
    area.extent[along] = whole - length - parted;
    if (edge != "bottom" && edge != "right")
      area.offset[along] += static_cast<std::int32_t>(length + parted);
    return area;
  }

  // From the dock its room's connection hands the same Rect, the outermost, as far down
  // as docks go; then the buttons, in the order the view lists the panels, as they
  // changed.
  void seat_all(const VP::View &view, glm::uvec2 cell) {
    _seated.clear();
    _seams.clear();
    _framed_for.reset();
    _outermost.clear();
    VP_VIEW::Rect area = *_area;
    if (const VP::Connection *const root = room_of(view, &area, cell))
      for (const VP::Endpoint &to : root->to)
        if (to.node != _name) {
          if (to.port == area_port && to.node.ends_with(split_node))
            _outermost = seated_by(to.node);
          seat(view, to, area, cell);
        }
    std::ranges::stable_sort(_seated, {}, &Seated::listed);
    _seats->seated = _seated;
    _seats->outermost = _outermost;
    _seats->seams.clear();
    for (const Seam &each : _seams)
      _seats->seams.push_back(halves(each.area, each.whole, each.along, each.ratio).seam);
    write_buttons(view);
  }

  // A button a kind of panel, in the order its kinds param names them, lit while one of
  // them shows, only as they change, so a frame allocates nothing for them (CPP10). One
  // panel of a kind is its own button; several are one named for their kind alone, as
  // terminal, whose press lists them (panel list), each by where it is, and a second
  // press shuts them. The last of the dockings hands on those of the one whose panels
  // show, which its cook finds.
  void write_buttons(const VP::View &view) {
    Kinds kinds = kinds_of(view);
    VP_VIEW::Items buttons;
    _listed.clear();
    _held_by.clear();
    for (const Seated &seated : _seated)
      if (const std::optional<Content> held = content_of(view, seated.panel))
        _held_by.emplace(seated.panel, held->tabs.node);
    for (auto &[kind, panels] : kinds) {
      if (panels.size() == 1) {
        // A copy alone, as graph2 once the first went, is the kind's panel now: its
        // button names the kind, as a terminal's conversations still name theirs.
        if (panels.front().label.starts_with(kind))
          panels.front().label = kind;
        buttons.push_back(std::move(panels.front()));
        continue;
      }
      const std::string line = std::format("{} {}", list_usage, kind);
      buttons.push_back(
          {.label = kind,
           .command = line,
           .current = std::ranges::any_of(panels, &VP_VIEW::Item::current)});
      _listed.emplace_back(kind, std::move(panels));
    }
    if (buttons != _own_buttons)
      _own_buttons = std::move(buttons);
    if (!_head && _own_buttons != *_buttons)
      *_buttons = _own_buttons;
  }

  // Its panels' buttons by kind, and a button each kind its desk left out, which adds
  // it back, in the order its kinds param names them.
  Kinds kinds_of(const VP::View &view) const {
    Kinds kinds;
    for (const Seated &seated : _seated) {
      if (seated.bare)
        continue;
      const std::string_view kind = kind_of(seated.panel);
      auto group = std::ranges::find(kinds, kind, &Kinds::value_type::first);
      if (group == kinds.end())
        group = kinds.insert(kinds.end(), {std::string(kind), {}});
      group->second.push_back(button_of(view, seated));
    }
    for (const std::string &kind : _kinds)
      // A press runs its line as typed, in the view the desk shown is for, so the line
      // names the docking's own view, as send does.
      if (left_out(kind))
        kinds.push_back(
            {kind,
             {{.label = kind,
               .command = std::format("{}: {}", _view, adding(_panels, kind))}}});
    std::ranges::stable_sort(kinds, {}, [&](const auto &group) {
      return std::ranges::find(_kinds, group.first) - _kinds.begin();
    });
    return kinds;
  }

  // A panel's button, lit while it shows, whose press hides it or brings it back. A
  // panel with no strip has none: it is what it holds, which shows and hides by its own,
  // as the desks by their tabs. A terminal holding conversations' tabs alone is named for
  // them, as ai #3, not as a terminal.
  VP_VIEW::Item button_of(const VP::View &view, const Seated &seated) const {
    std::string_view label = short_name(seated.panel);
    if (label.ends_with(panel_suffix))
      label.remove_suffix(panel_suffix.size());
    const std::optional<Content> held = content_of(view, seated.panel);
    const VP_VIEW::Terminal *const terminal = held ? terminal_in(*held) : nullptr;
    const std::vector<std::string> chats = terminal && holds_chats_alone(view, *terminal)
                                               ? chats_held(view, *terminal)
                                               : std::vector<std::string>();
    const bool shows = seated.area.extent.x != 0 && seated.area.extent.y != 0;
    return {.label =
                !chats.empty()
                    ? std::format("{}{}",
                                  terminal->chat_line(number<std::size_t>(chats.front())),
                                  chats.size() > 1 ? std::format(" +{}", chats.size() - 1)
                                                   : std::string())
                    : std::string(label),
            .command = std::format("panel {} {}", shows ? "hide" : "show", seated.panel),
            .current = shows,
            .menu = closes(seated) ? std::format("menu panel for {}", seated.panel)
                                   : std::string()};
  }

  // A kind's panels, as its button's press lists them: a graph named for where it is as
  // it lists, as graph - probe, as its own tab names its place, which a cd moves while
  // its panel stays; a terminal, and any other, as its button reads.
  VP_VIEW::Items listed(std::string_view kind) const override {
    const auto found = std::ranges::find(_listed, kind, &Kinds::value_type::first);
    if (found == _listed.end())
      return {};
    VP_VIEW::Items items = found->second;
    for (VP_VIEW::Item &item : items) {
      const std::string_view panel =
          std::string_view(item.command).substr(item.command.rfind(' ') + 1);
      if (const std::string where = where_of(panel);
          !where.empty() && item.label.starts_with(kind))
        item.label = std::format("{} - {}", kind, where);
    }
    return items;
  }

  // The last folder of the place a panel's graph shows; empty for none, as at the top of
  // the start view, which names no folder, and for a terminal, whose folder is its own.
  std::string where_of(std::string_view panel) const {
    const auto held = _held_by.find(panel);
    if (held == _held_by.end() || !_graphs)
      return {};
    const std::string_view node = held->second;
    for (const VP_VIEW::Graph *const graph : *_graphs)
      if (graph->name() == node) {
        std::filesystem::path folder(graph->place().folder);
        if (!folder.has_filename())
          folder = folder.parent_path();
        return folder.filename().generic_string();
      }
    return {};
  }

  // Whether panel close takes a panel, as its desk's lines add its kind, or a copy of
  // it; a right press on its button opens the menu of menu.ini's [panel] for it.
  bool closes(const Seated &seated) const {
    return nested() && std::ranges::any_of(_kinds, [&](const std::string &kind) {
             return has_kind(seated.kind, kind);
           });
  }

  // Whether its kinds param lists a kind no panel seated holds, as its desk left it out.
  bool left_out(std::string_view kind) const {
    return std::ranges::find(_kinds, kind) != _kinds.end() &&
           std::ranges::none_of(_seated, [&](const Seated &seated) {
             return has_kind(seated.kind, kind);
           });
  }

  // The kinds its panels param names in the view as the lines so far left it, which its
  // own list follows at the bind after.
  std::vector<std::string> panels_named(const VP::View &view) const {
    const std::string_view named = held_param(view, _name, panels_param);
    return named.empty() ? _kinds : split_names(named);
  }

  // Whether a close let a kind go, by that view: its panels param names it no longer,
  // while its desk takes the kind's nodes only at its next cook (F-402).
  bool closed(const VP::View &view, std::string_view kind) const {
    const std::vector<std::string> panels = panels_named(view);
    return std::ranges::find(_kinds, kind) != _kinds.end() &&
           std::ranges::find(panels, kind) == panels.end();
  }

  // Whether a line finds a kind left out: closed, or held by no panel a dock seats in
  // that view, which the panels its last cook seated are a frame or two behind (F-402).
  bool left_out(const VP::View &view, std::string_view kind) const {
    const auto holds = [&](const VP::Node &node) {
      const std::string_view bar = node.name;
      if (!bar.ends_with(bar_node) || !owns(bar) || !feeding(view, bar))
        return false;
      const std::vector<std::string> kinds =
          kinds_of(view, bar.substr(0, bar.size() - bar_node.size()));
      return std::ranges::find(kinds, kind) != kinds.end();
    };
    return closed(view, kind) || (std::ranges::find(_kinds, kind) != _kinds.end() &&
                                  std::ranges::none_of(view.nodes, holds));
  }

  // The line adding a kind back: its panels param naming it beside those given, in the
  // order its kinds param lists them.
  std::string adding(std::span<const std::string> panels, std::string_view kind) const {
    std::string listed;
    for (const std::string &each : _kinds)
      if (each == kind || std::ranges::find(panels, each) != panels.end())
        listed.append(listed.empty() ? "" : ",").append(each);
    return std::format("param set {} {} {}", _name, panels_param, listed);
  }

  // A dock's half that seats no panel, as its desk left one out, gets no room, its other
  // half all of it, as a hide gives it, the ratio before kept so a panel coming back
  // there gets it back. Only with kinds listed, whose desk may leave one out. Read in the
  // view as the changes so far left it, which the line acts on, each line replacing it:
  // a desk laid anew this frame under the same names, as the desks part lays one its
  // kept file left in error, seats what the view as this frame runs it did not.
  void give_empty_none(VP::Cook &frame) {
    if (_kinds.empty())
      return;
    for (const Seam &seam : _seams) {
      const VP::View *const now = frame.view(_view);
      if (!now)
        return;
      const bool first = seats(*now, seam.split, half_ports[0]);
      // Listed while a half is empty, and until its panel, back, shows again, which
      // show_panel reads: an undo of the close, both halves showing, drops it here.
      if (first != seats(*now, seam.split, half_ports[1])) {
        if (std::ranges::find(_emptied, seam.split) == _emptied.end())
          _emptied.push_back(seam.split);
      } else if (seam.ratio > 0.0f && seam.ratio < 1.0f) {
        std::erase(_emptied, seam.split);
      }
      if (first == seats(*now, seam.split, half_ports[1]) ||
          (first ? seam.ratio >= 1.0f : seam.ratio <= 0.0f))
        continue;
      if (seam.ratio > 0.0f && seam.ratio < 1.0f)
        _ratios[seam.split] = seam.ratio;
      frame.commands().send(std::format(
          "{}: param set {} ratio {}", _view, seam.split, first ? 1 : 0));
    }
  }

  // Whether a split's half seats a panel: reaches a bar, or a split whose half does.
  static bool seats(const VP::View &view,
                    std::string_view split,
                    std::string_view half,
                    std::size_t depth = 0) {
    for (const VP::Connection &connection : view.connections)
      if (connection.from.node == split && connection.from.port == half)
        for (const VP::Endpoint &to : connection.to)
          if (to.port == area_port &&
              (!to.node.ends_with(split_node) ||
               (depth < view.connections.size() &&
                (seats(view, to.node, half_ports[0], depth + 1) ||
                 seats(view, to.node, half_ports[1], depth + 1)))))
            return true;
    return false;
  }

  // A kind its panels param gained shows once a panel of it is seated, as lines adding it
  // back seat it where it hid, its dock giving it none.
  void show_gained(VP::Cook &frame) {
    for (auto kind = _gained.begin(); kind != _gained.end();) {
      bool seated = false;
      for (const Seated &each : _seated)
        if (has_kind(each.kind, *kind)) {
          seated = true;
          if (each.area.extent.x == 0 || each.area.extent.y == 0)
            frame.commands().send(std::format("{}: panel show {}", _view, each.panel));
        }
      // Its place taken meanwhile, its lines leave it out of any: panel show finds one.
      if (const VP::View *const now = seated ? nullptr : frame.view(_view))
        for (const VP::Node &node : now->nodes)
          if (unseated(*now, node.name) && kind_of(node.name) == *kind) {
            frame.commands().send(std::format("{}: panel show {}", _view, node.name));
            seated = true;
            break; // the line replaced the view
          }
      kind = seated ? _gained.erase(kind) : std::next(kind);
    }
  }

  // Whether the maximize holds, as the lines so far left the view: a dock it gave its
  // panel's half all of, on the panel's way, still gives it all.
  bool maximize_holds(const VP::View &view) const {
    if (_maximized.panel.empty())
      return false;
    for (std::optional<Seating> seating =
             seating_of(view, _maximized.panel + std::string(bar_node));
         seating;
         seating = seating_of(view, seating->split))
      if (seating->gives_none(1 - seating->half) && held_split(seating->split))
        return true;
    return false;
  }

  // An undo, a show of another panel, a drag of a seam or a merge of the panel gives
  // some room back without a second maximize, and once no dock gives the panel all, or
  // the panel is gone, the maximize has ended. Until then its lists stay whole, a dock
  // given back too, so an undo of a show, giving it all again, finds it held as before
  // (F-366); a dock no longer on the panel's way, or seated in the room and gone since,
  // leaves them.
  void still_maximized(const VP::View &view) {
    if (!maximize_holds(view)) {
      _maximized = {};
      return;
    }
    std::vector<Seating> way;
    for (std::optional<Seating> seating =
             seating_of(view, _maximized.panel + std::string(bar_node));
         seating;
         seating = seating_of(view, seating->split))
      way.push_back(*seating);
    const auto off = [&](const std::string &split) {
      return std::ranges::find(way, split, &Seating::split) == way.end();
    };
    std::erase_if(_maximized.splits, off);
    std::erase_if(_maximized.hid, off);
    std::erase_if(_maximized.seated,
                  [&](const HeldDock &dock) { return !seating_of(view, dock.split); });
  }

  // Whether the maximize that holds gave its panel's half all of a dock's split.
  bool held_split(std::string_view split) const {
    return std::ranges::find(_maximized.splits, split) != _maximized.splits.end();
  }

  // Whether a dock was seated in the room the maximize holds while it held.
  bool seated_held(std::string_view split) const {
    return std::ranges::find(_maximized.seated, split, &HeldDock::split) !=
           _maximized.seated.end();
  }

  // Whether a dock above a seat bounds nothing in the room a maximize holds: one the
  // maximize gave its panel's half all of, or one that gave it all before, giving the
  // seat's side all now (F-366).
  bool held_by(const Seating &seating) const {
    return seating.gives_none(1 - seating.half) &&
           (held_split(seating.split) ||
            std::ranges::find(_maximized.hid, seating.split) != _maximized.hid.end());
  }

  // Whether a seat is in the room a maximize holds, still_maximized read first: the
  // maximized panel's bar, a dock seated in the room while it held, or one under such.
  bool held_room(const VP::View &view, std::string_view seat) const {
    if (_maximized.panel.empty())
      return false;
    if (seat == _maximized.panel + std::string(bar_node) || seated_held(seat))
      return true;
    for (std::optional<Seating> seating = seating_of(view, seat); seating;
         seating = seating_of(view, seating->split))
      if (seated_held(seating->split))
        return true;
    return false;
  }

  // Whether a seat's place along an axis is read in the room a maximize holds, as one
  // that maximize's end moves: it holds, and a dock seated in the room while it held, of
  // that axis, lies above the seat.
  bool
  held_along(const VP::View &view, std::string_view seat, glm::length_t along) const {
    if (!maximize_holds(view))
      return false;
    for (std::optional<Seating> seating = seating_of(view, seat); seating;
         seating = seating_of(view, seating->split))
      if (const auto dock =
              std::ranges::find(_maximized.seated, seating->split, &HeldDock::split);
          dock != _maximized.seated.end() && dock->along == along)
        return true;
    return false;
  }

  // The dock seating a panel a move or a split seated, in the room a maximize holds or
  // not, a share of that room or of the whole, so that maximize's end moves it or leaves
  // it: read once keep_outermost named the docks as they stay, as that may swap the one
  // seating the panel with the outermost (F-366). A move reuses the panel's own dock,
  // which then is no dock the maximize gave all, whatever it was before.
  void hold_seated(const VP::View &view,
                   const std::string &panel,
                   glm::length_t along,
                   bool held) {
    const std::optional<Seating> seating =
        seating_of(view, panel + std::string(bar_node));
    if (!seating)
      return;
    const std::string &split = seating->split;
    std::erase(_maximized.splits, split);
    std::erase(_maximized.hid, split);
    std::erase_if(_maximized.seated,
                  [&](const HeldDock &dock) { return dock.split == split; });
    if (held)
      _maximized.seated.push_back({.split = split, .along = along});
  }

  // Where each dock seated in the room while the maximize held lies along its axis, in
  // the room as it is, as a line finds them before it changes the view.
  std::vector<std::pair<float, float>> held_places(const VP::View &view) const {
    std::vector<std::pair<float, float>> places;
    for (const HeldDock &dock : _maximized.seated)
      places.push_back(shown_place(view, dock.split, dock.along, true));
    return places;
  }

  // After a line gave a maximize's room back, or took it again, by some docks or all,
  // each dock seated in the room while it held moves from the place it had, was, to the
  // same share of the one it has now: in the room as it is while the maximize holds,
  // else once every panel shows; with it the seams, kept ratios and kept places inside
  // along its axis, as rescale_seat moves them, so a split made there keeps its halves'
  // shares. One inside another that moves along that axis moves with it. No other seam
  // moves, as none other is a share of the room (F-366). In before, where the line read
  // each seam, a seam moved lay where it moves to, so no push takes it for a divider
  // dragged into a panel's room.
  void rescale_held(VP::Call &call,
                    std::span<const std::pair<float, float>> was,
                    Spots *before) {
    const VP::View &view = *call.view(_view);
    const bool holds = maximize_holds(view);
    const std::vector<HeldDock> &docks = _maximized.seated;
    std::vector<std::pair<float, float>> now;
    for (const HeldDock &dock : docks)
      now.push_back(shown_place(view, dock.split, dock.along, holds));
    const auto moves = [&](std::size_t at) {
      return at < was.size() && now[at] != was[at] && seating_of(view, docks[at].split);
    };
    const auto inside_moving = [&](std::size_t at) {
      for (std::optional<Seating> up = seating_of(view, docks[at].split); up;
           up = seating_of(view, up->split))
        for (std::size_t other = 0; other < docks.size(); ++other)
          if (other != at && docks[other].split == up->split &&
              docks[other].along == docks[at].along && moves(other))
            return true;
      return false;
    };
    std::vector<std::pair<std::string, float>> lines;
    for (std::size_t at = 0; at < docks.size(); ++at)
      if (moves(at) && !inside_moving(at))
        std::ranges::move(
            rescale_seat(view, docks[at].split, docks[at].along, was[at], now[at]),
            std::back_inserter(lines));
    for (const auto &[split, ratio] : lines) {
      if (before)
        if (const auto spot = std::ranges::find(*before, split, &Spot::split);
            spot != before->end())
          spot->at = ratio;
      send(call, std::format("param set {} ratio {:.3f}", split, ratio));
    }
  }

  // The buttons of the docking a kind's line goes to, as the last hands them on.
  void hand_buttons() {
    const VP_VIEW::Items &shown = docking_for({}).buttons();
    if (shown != *_buttons)
      *_buttons = shown;
  }

  void seat(const VP::View &view,
            const VP::Endpoint &end,
            const VP_VIEW::Rect &area,
            glm::uvec2 cell) {
    const auto node = std::ranges::find(view.nodes, end.node, &VP::Node::name);
    if (node == view.nodes.end() || end.port != area_port)
      return;
    if (end.node.ends_with(split_node)) {
      const glm::length_t along = param_value(*node, "axis") == "y" ? 1 : 0;
      const float ratio = _slid && _slid->split == end.node
                              ? _slid->ratio
                              : number<float>(param_value(*node, "ratio"));
      // The whole a desk's docks count in is its room, which its own area is too.
      const bool counts = connected(view, end.node, whole_port);
      _seams.push_back({.split = end.node,
                        .area = area,
                        .whole = counts ? *_area : area,
                        .along = along,
                        .ratio = ratio,
                        .counts_whole = counts});
      const Halves split = halves(area, _seams.back().whole, along, ratio);
      for (const VP::Connection &connection : view.connections)
        if (connection.from.node == end.node && connection.from.port != "rects")
          for (const VP::Endpoint &to : connection.to)
            seat(view,
                 to,
                 connection.from.port == half_ports[0] ? split.first : split.second,
                 cell);
    } else if (end.node.ends_with(bar_node)) {
      const auto rows = number<std::uint32_t>(param_value(*node, "size"));
      VP_VIEW::Rect strip = area;
      strip.extent.y = bar_length(rows, cell.y, area.extent.y);
      const std::string_view panel =
          std::string_view(end.node).substr(0, end.node.size() - bar_node.size());
      const bool adds = adds_tab(view, panel);
      _seated.push_back({.panel = std::string(panel),
                         .area = area,
                         .strip = strip,
                         .close = close_of(strip, cell),
                         .plus = plus_of(strip, cell, adds),
                         .listed = static_cast<std::size_t>(node - view.nodes.begin()),
                         .kind = VP::joined(kinds_of(view, panel)),
                         .adds = adds,
                         .bare = rows == 0});
    }
  }

  // What of the pointer the docking part follows itself, the rest being the
  // docking-pointer part's, which sends it lines: a seam between panels pressed, which
  // its split's drag moves, moves the panels beside it as it goes, their strips and marks
  // with them, as the split works out its ratio, which it sets as it is let go; a press
  // while its list shows shuts that; and a press on a panel's strip finds what the node
  // following the pointer reads of that panel in its seats: what to give the keys, and
  // whether a move to its own edge splits it, as what the panel holds is then.
  void follow(VP::Cook &frame, const VP::Event &event, glm::uvec2 cell) {
    using On = VP_VIEW::Pressed::On;
    if (event.kind == VP::Event::Kind::pointer) {
      _pointer = event.at;
      if (_slid && _slid->held) {
        // As the split keeps it, so a desk beside another dragged shut keeps its way
        // back, which its project tab shows but gives no room, and a desk's seam stops
        // a cell short of the next, as the split reads the view.
        const Slid &slid = *_slid;
        const float at =
            ratio_at(slid.whole, slid.along, slid.ratio, _pointer[slid.along]);
        _slid->ratio =
            slid.counts_whole
                ? kept_beside(frame.view(),
                              slid.split,
                              slid.area,
                              slid.whole,
                              {.along = slid.along, .ratio = slid.ratio},
                              at,
                              cell[slid.along],
                              cut_of)
                : kept_open(at, slid.area.extent[slid.along], cell[slid.along]);
        seat_all(frame.view(), cell);
      }
    } else if (event.kind == VP::Event::Kind::button && event.down && !_list->empty()) {
      // While the list shows, a press only shuts it, as a menu's does: a pick on it is
      // its hit's, and presses no mark, seam or strip of a panel under it.
      _list_pressed = true;
    } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
      _pressing = event.down;
      const VP_VIEW::Pressed pressed =
          event.down ? VP_VIEW::pressed(*_seats, _pointer) : VP_VIEW::Pressed{};
      if (!event.down && _slid) {
        _slid->held = false;
      } else if (pressed.on == On::seam) {
        _slid = Slid{_seams[pressed.at]};
      } else if (pressed.on == On::strip) {
        Seated &seated = _seated[pressed.at];
        seated.reader = keys_for(frame.view(), seated.panel);
        seated.splits = splits(frame.view(), *frame.view(""), seated.panel);
        _seats->seated[pressed.at].reader = seated.reader;
        _seats->seated[pressed.at].splits = seated.splits;
      }
    }
  }

  // Whether panel move splits a panel at its own edge, as a drag then offers: one holding
  // several lets the one it shows go; a graph or a terminal gets a copy beside it, a
  // terminal's taking the conversation's tab it shows; an output panel gives the pin it
  // shows a panel of its own, or an empty one beside it, as its project alone does.
  bool splits(const VP::View &view, const VP::View &top, const std::string &panel) const {
    if (several(view, top, panel) || !deck_in(view, panel).empty() ||
        !pinned_in(view, panel).empty())
      return true;
    const std::optional<Content> held = content_of(view, panel);
    return held && (graph_of(*held) || terminal_in(*held));
  }

  // Whether a panel holds several contents, as a stack, or an editor holding several
  // files, or a deck holding several views hosted, so the one it shows may leave it for a
  // panel beside it; a deck holding fewer in a stack still leaves the stack several.
  bool
  several(const VP::View &view, const VP::View &top, const std::string &panel) const {
    if (const std::string deck = deck_in(view, panel);
        !deck.empty() && held(view, top, deck).size() >= 2)
      return true;
    const std::optional<Content> held = content_of(view, panel);
    if (!held)
      return false;
    if (const VP_VIEW::Editor *const editor = editor_of(*held))
      return editor->count() > 1;
    return !stack_of(view, *held).empty();
  }

  // The kinds a panel holds, each once: one, as a move into it of another refused keeps
  // it, but in a panel a file kept before that holds two (unmix).
  std::vector<std::string> kinds_of(const VP::View &view, std::string_view panel) const {
    std::vector<std::string> kinds;
    if (const std::optional<Content> held = content_of(view, panel))
      kinds_in(view, *held, kinds);
    return kinds;
  }

  // The kinds a content holds, each once: a stack's, both halves'; another's, the kind of
  // the manifest's panel seating it, wherever moves took it since, as ide.output-bar's
  // is output; or, for one a move added, an editor, a graph or a deck, the name of what
  // its tabs come from less the number a second one takes, as ide.editor2's is editor and
  // ide.graph2's, under its find bar ide.graph-find2, graph.
  void kinds_in(const VP::View &view,
                const Content &content,
                std::vector<std::string> &kinds) const {
    if (content.area.empty())
      return;
    if (const std::string stack = stack_of(view, content); !stack.empty()) {
      for (std::size_t half = 0; half < half_ports.size(); ++half)
        if (const std::optional<Content> inside = half_of(view, stack, half))
          kinds_in(view, *inside, kinds);
      return;
    }
    const std::optional<Holder> seated =
        _written_read ? holder_of(_written, content.area.front().node) : std::nullopt;
    std::string kind(
        kind_of(seated ? std::string_view(seated->panel) : tabs_name(content)));
    if (std::ranges::find(kinds, kind) == kinds.end())
      kinds.push_back(std::move(kind));
  }

  // The deck a panel's content reaches, as the Rect its bar leaves reaches it, as the
  // output panel's, behind its switch, or one alone in a panel; empty for none. Only one
  // this docking owns: a desk the room seats reaches its own deck, its own docking's.
  std::string deck_in(const VP::View &view, std::string_view panel) const {
    for (const VP::Node &node : view.nodes)
      if (node.recipe == deck_recipe && owns(node.name) && holds(view, panel, node.name))
        return node.name;
    return {};
  }

  // The views a deck holds that are hosted beside the view it runs in, in its order.
  std::vector<std::string>
  held(const VP::View &view, const VP::View &top, std::string_view deck) const {
    const auto node = std::ranges::find(view.nodes, deck, &VP::Node::name);
    std::vector<std::string> views = node == view.nodes.end()
                                         ? std::vector<std::string>()
                                         : split_names(param_value(*node, holds_param));
    auto hosted = projects(top, _view);
    std::erase_if(views, [&](const std::string &name) {
      return std::ranges::none_of(
          hosted, [&](const VP::Child &child) { return child.name == name; });
    });
    return views;
  }

  // The panel shown whose content holds the node in focus, found again only as the focus
  // moves or the panels are seated anew, so a frame allocates nothing for it; none while
  // no node has the focus, or none of its host's typed reaches it.
  std::optional<std::size_t> focused(const VP::View &view) {
    if (!_typed || (_framed_for && *_framed_for == _typed->focus))
      return _framed;
    _framed_for = _typed->focus;
    _framed.reset();
    for (std::size_t at = 0; at < _seated.size() && !_typed->focus.empty(); ++at)
      if (_seated[at].area.extent.x != 0 && _seated[at].area.extent.y != 0 &&
          holds(view, _seated[at].panel, _typed->focus))
        _framed = at;
    return _framed;
  }

  // Whether a panel's content holds the node, as the Rect its bar leaves reaches it.
  static bool holds(const VP::View &view, std::string_view panel, std::string_view node) {
    return reaches(view, {std::string(panel) + std::string(bar_node)}, node);
  }

  // Whether a Rect the nodes given hand on reaches the node: along each connection into a
  // node's area, as a find bar hands its text the rest of its own and a switch hands one
  // half the room.
  static bool
  reaches(const VP::View &view, std::vector<std::string> reached, std::string_view node) {
    if (std::ranges::find(reached, node) != reached.end())
      return true;
    for (std::size_t at = 0; at < reached.size(); ++at)
      for (const VP::Connection &connection : view.connections)
        if (connection.from.node == reached[at])
          for (const VP::Endpoint &to : connection.to) {
            if (to.port != area_port ||
                std::ranges::find(reached, to.node) != reached.end())
              continue;
            if (to.node == node)
              return true;
            reached.push_back(to.node);
          }
    return false;
  }

  // Each answers here once it worked, as focus shows a panel on its way; panel move, a
  // drag sends many times a second, answers nothing (RV10).
  void command(VP::Call &call) override {
    const std::string panel =
        call.arguments().empty() ? std::string() : std::string(call.arguments().front());
    // A node panel move, grab or lines names that no docking owns, as a desk, goes to
    // the docking owning the panel holding it.
    const std::optional<Holder> holder =
        call.is(_move) || call.is(_grab) || call.is(_lines)
            ? holding(*call.view(_view), panel)
            : std::nullopt;
    VP_VIEW::Docking &docking = docking_for(holder ? holder->panel : panel);
    if (call.is(_move)) {
      docking.move(call);
      docking.name_added(call);
    } else if (call.is(_grab)) {
      docking.grab(call, panel);
    } else if (call.is(_lines)) {
      docking.lines(call, panel);
    } else if (call.is(_hide)) {
      docking.hide(call, panel);
      docking.name_added(call);
      call.reply(std::format("hid {}", panel));
    } else if (call.is(_show)) {
      docking.show(call, panel);
      call.reply(std::format("showed {}", panel));
    } else if (call.is(_maximize)) {
      docking.maximize(call, panel);
    } else if (call.is(_close) || call.is(_close_force)) {
      docking.close(call, panel, call.is(_close_force));
      docking.name_added(call);
    } else if (call.is(_focus)) {
      docking.focus(call, panel);
    } else if (call.is(_list_command)) {
      call.no_step();
      list_kind(call, docking, panel);
    }
  }

  // panel list: the buttons of a kind's panels, of the docking whose panels show, as a
  // column dropping right under the menubar's button for them, where its hit hands the
  // place of the button whose hover sent the line to the list that shows them.
  // The press on the button that sent it shut the list a cook or two before, as any press
  // does: that list stays shut, so a second press on the button shuts what the first
  // opened.
  void list_kind(VP::Call &call, const VP_VIEW::Docking &docking, std::string_view kind) {
    VP_VIEW::Items panels = docking.listed(kind);
    if (panels.empty())
      throw std::runtime_error(std::format(
          "the desk shown holds less than two {} panels; its button shows or hides one",
          kind));
    if (kind == _shut_kind && _cooks <= _shut_at + shut_cooks) {
      _shut_kind.clear();
      return call.reply(std::format("shut the list of {} panels", kind));
    }
    _list_kind = kind;
    const std::size_t count = panels.size();
    *_list = std::move(panels);
    _list_at = {static_cast<std::int32_t>(_pointer.x), _area->offset.y};
    _list_pressed = false;
    call.reply(std::format("listed the {} {} panels", count, kind));
  }

  // The list shuts the frame after a press, which ran the line of one of it if on it, and
  // as the pointer goes off it below the menubar, or along the menubar further from where
  // it opened than the list is wide, either side, as the list drops from its button's
  // left, which may lie left of the pointer by as much as the button is wide: as wide as
  // its longest label and a few cells, as tall as its rows and one.
  void follow_list(glm::uvec2 cell) {
    if (_list->empty())
      return;
    std::size_t longest = 0;
    for (const VP_VIEW::Item &item : *_list)
      longest = std::max(longest, item.label.size());
    const glm::vec2 from(_list_at);
    const glm::vec2 room =
        glm::vec2(cell) * glm::vec2(longest + list_cells, _list->size() + 1);
    const bool along = _pointer.x >= from.x - room.x && _pointer.x <= from.x + room.x;
    const bool pressed = std::exchange(_list_pressed, false);
    if (pressed || !along || (_pointer.y >= from.y && _pointer.y > from.y + room.y)) {
      _shut_kind = pressed ? _list_kind : std::string();
      _shut_at = _cooks;
      _list->clear();
      _list_at = {};
    }
  }

  // The docking a line is for: of those whose own the node it names is, the most
  // specific, as a desk's before the one seating the desks; for a kind or none, the most
  // specific shown whose own node has the keys, as of two desks shown the one a person
  // types in, though the panel holding it hides; with the keys in no node, the one that
  // had them last, as the desk a person typed in last, never the one whose name is
  // longer; else the most specific shown, else this one, which refuses what none takes.
  // A word naming a node has a dot, as a view's nodes are inside its top node, and a
  // kind none. The head, which takes the lines, looks each frame for its buttons, so it
  // knows the one that had the keys last.
  VP_VIEW::Docking &docking_for(std::string_view named) {
    const auto most = [&](const auto &takes) {
      VP_VIEW::Docking *found = nullptr;
      for (VP_VIEW::Docking *const docking : *_dockings)
        if (takes(*docking) && (!found || parent_of(docking->name()).size() >
                                              parent_of(found->name()).size()))
          found = docking;
      return found;
    };
    VP_VIEW::Docking *found = nullptr;
    if (named.find('.') != std::string_view::npos)
      found = most([&](const VP_VIEW::Docking &each) { return each.owns(named); });
    if (!found) {
      found = most(
          [](const VP_VIEW::Docking &each) { return each.shown() && each.holds_keys(); });
      if (found)
        _keys_were = found->name();
    }
    if (!found)
      found = most([&](const VP_VIEW::Docking &each) {
        return each.shown() && each.name() == _keys_were;
      });
    if (!found)
      found = most([](const VP_VIEW::Docking &each) { return each.shown(); });
    return found ? *found : *this;
  }

  const std::string &name() const override {
    return _name;
  }

  // Inside the node it sits in, nested; any node of its view, sitting at the view's top.
  bool owns(std::string_view node) const override {
    return !nested() || (node != _parent && VP::within(node, _parent));
  }

  bool shown() const override {
    return _area && _area->extent.x != 0 && _area->extent.y != 0;
  }

  const VP_VIEW::Items &buttons() const override {
    return _own_buttons;
  }

  bool holds_keys() const override {
    return _typed && !_typed->focus.empty() && owns(_typed->focus);
  }

  // The next panel of the kind after the one in focus, else its first, which shows if it
  // hid, and the node in it that reads the keys takes them: the one whose tabs its strip
  // shows, else the first of the keys part's readers it holds, as a find bar's comes
  // after the text it finds in. A focus line, so the keys part keeps one owner of where
  // keys go.
  void focus(VP::Call &call, std::string_view word) override {
    const VP::View &view = *call.view(_view);
    // A kind, as F2's panel focus terminal, goes round a terminal's tabs; a panel or a
    // node named, as a press on a terminal's own tab names its command line, shows it.
    const bool by_kind = std::ranges::any_of(
        _seated, [&](const Seated &seated) { return seated.kind == word; });
    const std::optional<Holder> holder =
        std::ranges::any_of(_seated,
                            [&](const Seated &seated) {
                              return seated.panel == word || seated.kind == word;
                            })
            ? std::nullopt
            : holder_of(view, word);
    if (holder)
      word = holder->panel;
    std::vector<std::size_t> kind;
    std::vector<std::string> kinds;
    // By the kind it holds, as panel move tells kinds, not by its name: a layout kept
    // before split panels were named for their kind names one for its content, as
    // ide.output-bar-panel.
    for (std::size_t at = 0; at < _seated.size(); ++at) {
      const std::string &named = _seated[at].kind;
      if (_seated[at].panel == word || named == word)
        kind.push_back(at);
      if (!named.empty() && std::ranges::find(kinds, named) == kinds.end())
        kinds.push_back(named);
    }
    // A kind added back is a step, as panel show's is: with none, an undo of a line
    // before it would meet nodes and connections no step holds, and be refused (F-379).
    if (kind.empty() ? left_out(view, word) : closed(view, word)) {
      const std::string line = adding(panels_named(view), word);
      send(call, line);
      call.reply(std::format("added the {} panel back, as {} does: panel focus {} gives it "
                             "the keys once it shows",
                             word,
                             line,
                             word));
      return;
    }
    call.no_step(); // where a person looks, as a switch
    if (kind.empty())
      throw std::runtime_error(std::format(
          "no panel is a {}; the kinds seated are {}", word, VP::joined(kinds)));
    const std::optional<std::size_t> now = focused(view);
    if (by_kind && now && std::ranges::find(kind, *now) != kind.end() &&
        kind_of(_seated[*now].panel) == kind_of_chain(_terminals))
      if (const std::string line = next_tab(view, _seated[*now].panel); !line.empty()) {
        call.commands().send(line);
        call.reply(std::format("showed {}, in {}", line, _seated[*now].panel));
        return;
      }
    auto next = now ? std::ranges::find(kind, *now) : kind.end();
    next = next == kind.end() || ++next == kind.end() ? kind.begin() : next;
    const Seated &panel = _seated[*next];
    const std::string reader = reader_of(view, panel.panel);
    if (reader.empty())
      throw std::runtime_error(
          std::format("{} holds nothing that reads the keys", panel.panel));
    if (panel.area.extent.x == 0 || panel.area.extent.y == 0)
      show(call, panel.panel);
    send(call, std::format("focus {}", reader));
    // type begin goes to the terminal in focus, which a focus line moves the frame after.
    if (kind_of(panel.panel) == kind_of_chain(_terminals) && begins(call.commands())) {
      if (!_typed || _typed->focus == reader)
        send(call, own_tab_line);
      else
        _fronting = Fronting{
            .reader = reader, .from = _typed->focus, .line = std::string(own_tab_line)};
    }
    call.reply(std::format("focused {}, in {}", reader, panel.panel));
  }

  // The line showing the tab after the one a panel's terminal shows, in its strip's
  // order, its own first unless it holds conversations alone, so panel focus terminal,
  // as its key, goes round each terminal and every conversation it holds before the next
  // terminal; none past its last tab. The conversation its own tab talks in, as ai typed
  // there began, is that tab, not one more after it.
  std::string next_tab(const VP::View &view, std::string_view panel) const {
    const std::optional<Content> held = content_of(view, panel);
    const VP_VIEW::Terminal *const terminal = held ? terminal_in(*held) : nullptr;
    if (!terminal)
      return {};
    std::vector<std::size_t> tabs;
    const bool alone = holds_chats_alone(view, *terminal);
    if (!alone)
      tabs.push_back(0);
    const std::string_view own = alone ? std::string_view() : terminal->own_in(view);
    for (const std::string &chat : chats_held(view, *terminal))
      if (chat != own)
        tabs.push_back(number<std::size_t>(chat));
    const auto shown = std::ranges::find(tabs, terminal->shown());
    if (shown == tabs.end() || shown + 1 == tabs.end())
      return {};
    return terminal->chat_line(*(shown + 1));
  }

  // Whether a terminal takes the line that shows its own tab.
  static bool begins(VP::CommandPort &commands) {
    const std::vector<VP::Usage> usages = commands.usages();
    return std::ranges::any_of(usages, [](const VP::Usage &usage) {
      return usage.usage.starts_with(own_tab_line);
    });
  }

  // What reads the keys in what a panel shows, in a stack the half it shows: of the keys
  // part's readers, the one whose tabs that hands the strip, else the first its room
  // reaches; none for none.
  std::string reader_of(const VP::View &view, std::string_view panel) const {
    std::vector<std::string> readers;
    for (const VP::Connection &connection : view.connections)
      if (std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
            return to.node == _name && to.port == typed_port;
          }))
        for (const VP::Endpoint &to : connection.to)
          if (to.node != _name)
            readers.push_back(to.node);
    std::optional<Content> held = content_of(view, panel);
    for (std::string stack; held && !(stack = stack_of(view, *held)).empty();)
      held = half_of(view, stack, shown_in(view, stack));
    if (!held)
      return {};
    if (std::ranges::find(readers, held->tabs.node) != readers.end())
      return held->tabs.node;
    std::vector<std::string> room;
    for (const VP::Endpoint &to : held->area)
      room.push_back(to.node);
    for (const std::string &reader : readers)
      if (reaches(view, room, reader))
        return reader;
    return {};
  }

  // The half a stack shows, as its switch's shown param says.
  static std::size_t shown_in(const VP::View &view, std::string_view stack) {
    const auto node = std::ranges::find(view.nodes, stack, &VP::Node::name);
    return node != view.nodes.end() && param_value(*node, shown_switch) == half_ports[1]
               ? 1
               : 0;
  }

  // What a press on a panel's strip gives the keys first, as a press into it does: what
  // reads them in what the panel shows, none while the panel holds them already; so a
  // tab's line, which the hit part runs at its next cook, acts there: a graph's words go
  // up its own folders, not the folders of the graph in focus before.
  std::string keys_for(const VP::View &view, std::string_view panel) const {
    if (!_typed || holds(view, panel, _typed->focus))
      return {};
    return reader_of(view, panel);
  }

  // The keys go with a stack's half as it shows, when the half it hid had them, as a
  // press on a tab of the half hidden shows that half.
  void follow_shown(VP::Cook &frame) {
    if (!_typed || _typed->focus.empty())
      return;
    const std::optional<Holder> holder = holder_of(frame.view(), _typed->focus);
    if (!holder || !owns(holder->panel) || fronts(frame.view(), *holder).empty())
      return;
    if (const std::string reader = reader_of(frame.view(), holder->panel);
        !reader.empty() && reader != _typed->focus)
      frame.commands().send(std::format("{}: focus {}", _view, reader));
  }

  // Every dock above the panel gives its half all of its room, each ratio kept as hide
  // keeps it, so panel show of another gives its room back; a panel given all of it
  // already, or seated in the room a maximize holds, gets back the ratios that maximize
  // changed, a seam seated in the room moving to its share of the room's place once
  // every panel shows (F-366), or after a restart, which forgets them, every dock above
  // it its ratio from before it hid a half, or halved, each panel then kept a cell as a
  // show keeps it. A panel of a kind its desk let go, as panel close lets it go, comes
  // back as show brings it, and a maximize once it shows gives it the room, as focus
  // does the keys.
  void maximize(VP::Call &call, const std::string &panel) override {
    const VP::View &view = *call.view(_view);
    still_maximized(view);
    std::vector<Seating> way; // from the panel up, read before a line changes the view
    for (std::optional<Seating> seating = seating_of(view, panel + std::string(bar_node));
         seating;
         seating = seating_of(view, seating->split))
      way.push_back(*seating);
    if (const std::string_view kind = kind_of(top_of(_parent, panel));
        nested() && owns(panel) &&
        (way.empty() ? left_out(view, kind) : closed(view, kind))) {
      const std::string line = adding(panels_named(view), kind);
      send(call, line);
      return call.reply(std::format("added the {} panel back, as {} does: panel maximize "
                                    "{} gives it the room once it shows",
                                    kind,
                                    line,
                                    panel));
    }
    if (way.empty())
      throw std::runtime_error(std::format("{} is no panel a dock seats", panel));
    const auto all = [](const Seating &seating) {
      return seating.gives_none(1 - seating.half);
    };
    // A panel that has all the desk, but for the docks seated in the room a maximize
    // holds while it held, which show it, gives the room back; in that room, by the docks
    // that maximize gave all, so one hidden before stays so.
    if (std::ranges::all_of(way, [&](const Seating &seating) {
          return all(seating) ||
                 (seated_held(seating.split) && !seating.gives_none(seating.half));
        })) {
      const bool room = held_room(view, panel + std::string(bar_node));
      const std::vector<std::string> hid = hidden_in(view, outermost_of(view).split);
      Spots before = spots_of(view);
      const std::vector<std::pair<float, float>> was = held_places(view);
      for (const Seating &seating : way) {
        if (room && !held_split(seating.split))
          continue;
        send(call,
             std::format("param set {} ratio {}",
                         seating.split,
                         kept_ratio(*call.view(_view), seating.split)));
      }
      rescale_held(call, was, &before);
      _maximized = {};
      fit(call, {panel}, hid, std::move(before));
      return call.reply(
          std::format("gave the other panels back the room {} took", panel));
    }
    if (_maximized.panel != panel)
      _maximized = {.panel = panel};
    const std::vector<std::pair<float, float>> was = held_places(view);
    std::vector<std::string> others;
    panels_in(view, outermost_of(view).split, others);
    std::erase(others, panel);
    keep_places(view, others);
    for (const Seating &seating : way) {
      if (all(seating)) {
        if (!held_split(seating.split) && !seated_held(seating.split) &&
            std::ranges::find(_maximized.hid, seating.split) == _maximized.hid.end())
          _maximized.hid.push_back(seating.split);
        continue;
      }
      if (!seating.gives_none(seating.half))
        _ratios[seating.split] = seating.ratio;
      if (!held_split(seating.split))
        _maximized.splits.push_back(seating.split);
      send(
          call,
          std::format("param set {} ratio {}", seating.split, seating.half == 0 ? 1 : 0));
    }
    rescale_held(call, was, nullptr);
    call.reply(std::format("maximized {}, the other panels given no room", panel));
  }

  // The ratio a dock had before it gave a half none, as a hide or a maximize keeps it,
  // else halving, of its place in a whole, as a desk's docks count in, once every dock
  // above it shows, so docks given back in any order, after a restart, which forgets
  // the ratios, halve each its own place, not one place twice (F-366): what a show or a
  // second maximize gives back, in the view as the lines so far left it. fit then keeps
  // each panel a cell, as a seam inside a half may have moved meanwhile.
  float kept_ratio(const VP::View &view, std::string_view split) const {
    const auto kept = _ratios.find(split);
    if (kept != _ratios.end() && kept->second > 0.0f && kept->second < 1.0f)
      return kept->second;
    if (!connected(view, split, whole_port))
      return even;
    return in_shown(view, split, cut_written(view, split)->along, even);
  }

  // Where a seat lies along an axis in the whole its docks count in, as ratios of it,
  // once every panel shows: from the nearest seam of a dock above it before it to the
  // nearest after, else the whole's ends, each dock that gives a half none, as a hide or
  // a maximize leaves it, at the ratio a show gives it back. Ratios alone, as the lines
  // so far left them, so a line reads it before any frame laid the docks out. Held: a
  // seat in the room a maximize holds, read as it is now, each dock the maximize gave
  // the room all of, or that gave it all before, bounding nothing (F-366). Nor does a
  // dock whose other half seats no panel, as a kind its desk let go leaves it: the desk
  // is as one that came without the kind, so a share of the place counts none of its
  // room, and a line's share draws as it reads, after a restart too (V08).
  std::pair<float, float> shown_place(const VP::View &view,
                                      std::string_view seat,
                                      glm::length_t along,
                                      bool held = false) const {
    std::pair<float, float> place{0.0f, 1.0f};
    for (std::optional<Seating> seating = seating_of(view, seat); seating;
         seating = seating_of(view, seating->split))
      if (const std::optional<Cut> cut = cut_written(view, seating->split);
          cut && cut->along == along && !(held && held_by(*seating)) &&
          !(seating->gives_none(1 - seating->half) &&
            !seats(view, seating->split, half_ports[1 - seating->half]))) {
        const float ratio = cut->ratio > 0.0f && cut->ratio < 1.0f
                                ? cut->ratio
                                : kept_ratio(view, seating->split);
        if (seating->half == 0)
          place.second = std::min(place.second, ratio);
        else
          place.first = std::max(place.first, ratio);
      }
    return place;
  }

  // Where a seat that shows lies along an axis now, as ratios of the whole, a dock that
  // gives it all bounding nothing: the place a drop's preview lights a share of.
  static std::pair<float, float>
  place_now(const VP::View &view, std::string_view seat, glm::length_t along) {
    std::pair<float, float> place{0.0f, 1.0f};
    for (std::optional<Seating> seating = seating_of(view, seat); seating;
         seating = seating_of(view, seating->split))
      if (const std::optional<Cut> cut = cut_written(view, seating->split);
          cut && cut->along == along && !seating->gives_none(1 - seating->half)) {
        if (seating->half == 0)
          place.second = std::min(place.second, cut->ratio);
        else
          place.first = std::max(place.first, cut->ratio);
      }
    return place;
  }

  // A share of a seat's place once every panel shows, along an axis, as a ratio of the
  // whole, in the steps param set keeps, so a dock put there divides that place as the
  // share asks; held, of its place in the room a maximize holds, as shown_place says.
  float in_shown(const VP::View &view,
                 std::string_view seat,
                 glm::length_t along,
                 float share,
                 bool held = false) const {
    return share_in(shown_place(view, seat, along, held), share);
  }

  // A share of a place, as a ratio of the whole, in the steps param set keeps.
  static float share_in(std::pair<float, float> place, float share) {
    const auto [low, high] = place;
    const float step = 1.0f / ratio_steps;
    return std::clamp(std::round((low + share * (high - low)) * ratio_steps) /
                          ratio_steps,
                      step,
                      1.0f - step);
  }

  // A panel a line gave room again, and where each seam lay before that line, so a push
  // knows which a divider dragged while the panel hid took into its room.
  struct Revealed {
    std::string panel;
    Spots before;
  };
  // The panels a fit is for, those a line showed or moved and those it gave room again,
  // and of them the latter; and where each seam lay before the first line, so the fit
  // knows every seam the lines moved. Waiting for a room with size, the seams the lines'
  // pushes moved, which the fit may move too, and what those pushes owe (Owed).
  struct Fitting {
    std::vector<std::string> panels;
    std::vector<Revealed> revealed;
    Spots before;
    std::vector<std::string> moved;
    std::vector<Owed> owed;
  };
  // Where a hidden panel lay once every panel showed, along x and y, as ratios of the
  // desk's whole, so a show gives it its room back (F-366).
  struct OldPlace {
    std::string panel;
    std::array<std::pair<float, float>, 2> spans;
  };

  // The panels a line showed or moved, and those it gave room again, which hid before
  // it, as hid names them, each show at least a cell of text where the room allows,
  // each seam moved no further than that needs, as fit_seams says (F-366): after a show,
  // a restore or a move gave a half room again, or a panel beside a target took part of
  // its place, seams inside kept their place in the room, past the half's edge maybe.
  // In the last room with size this docking seated, so a desk behind another, handed no
  // room this frame, fits as it shows again; a docking that never had room, before a
  // first frame or a desk added behind another, fits at the first frame it has some, by
  // lines answering the last line that asked. A script of panel lines fits by its run's
  // room, while log save keeps the lines fit sent, so a replay sets the same ratios
  // (V08).
  void fit(VP::Call &call,
           std::vector<std::string> panels,
           std::span<const std::string> hid,
           Spots before = {}) {
    const VP::View &view = *call.view(_view);
    std::vector<Revealed> revealed;
    for (std::string &panel : revealed_in(view, hid)) {
      panels.push_back(panel);
      revealed.push_back({.panel = std::move(panel), .before = before});
    }
    if (_room.extent.x == 0 || _room.extent.y == 0) {
      // A line that showed, moved and revealed no panel waits for nothing, so it records
      // nothing: where its seams lay is no later line's before (F-366).
      if (panels.empty())
        return;
      // Each panel given room again gets its place back at once, by the line's own
      // lines, as shares of the room, so a later line reads the seams as typed lines
      // would; the share of the room a seam takes is owed until a room has size, and so
      // is the fit, which reads the seams as they lay before the first line that asked:
      // a panel in the way keeps a cell only once there is a room. At that frame only
      // the panels still seated and shown are fitted, and the fit's lines answer the
      // last line that asked (Call::asked), however many frames and lines came between:
      // its undo step takes them while no step done since changed a view, so an undo of
      // a show takes back its fit; the log keeps them where they run, so a replay sets
      // the same ratios, and none where it kept that line nowhere, as an undo's answer
      // or a replay's (F-366).
      const auto add_once = [](std::vector<std::string> &to,
                               std::span<const std::string> names) {
        for (const std::string &name : names)
          if (std::ranges::find(to, name) == to.end())
            to.push_back(name);
      };
      VP::View pushed = view;
      std::vector<std::pair<std::string, float>> ratios;
      push_places(pushed, revealed, shares_room, {0, 0}, ratios, &_due.owed);
      for (const auto &[split, ratio] : ratios) {
        send(call, std::format("param set {} ratio {:.3f}", split, ratio));
        add_once(_due.moved, std::span(&split, 1));
      }
      add_once(_due.panels, panels);
      for (Spot &spot : before)
        if (!spot_of(_due.before, spot.split))
          _due.before.push_back(std::move(spot));
      _due_asked = call.asked();
      return;
    }
    for (const auto &[split, ratio] : fitted(view,
                                             {.panels = std::move(panels),
                                              .revealed = std::move(revealed),
                                              .before = std::move(before)}))
      send(call, std::format("param set {} ratio {:.3f}", split, ratio));
  }

  // The panels hid names that a line gave room again, as the lines so far left the view.
  static std::vector<std::string> revealed_in(const VP::View &view,
                                              std::span<const std::string> hid) {
    std::vector<std::string> revealed;
    for (const std::string &panel : hid)
      if (seating_of(view, panel + std::string(bar_node)) &&
          !hidden(view, panel + std::string(bar_node)))
        revealed.push_back(panel);
    return revealed;
  }

  // Whether a panel shows at least a cell of text each way, laid out in the last room
  // with size; one no room has laid out yet counts as having it, as nothing tells.
  bool has_cell(const VP::View &view, std::string_view panel) const {
    if (_room.extent.x == 0 || _room.extent.y == 0)
      return true;
    const VP_VIEW::Rect area =
        area_of(view, std::string(panel) + std::string(bar_node), _room, cut_written);
    return area.extent.x >= _font->font.cell.x && area.extent.y >= _font->font.cell.y;
  }

  // Where each seam of the desk lies, as a line reads it before its lines move any.
  Spots spots_of(const VP::View &view) const {
    Spots spots;
    if (const std::string root = outermost_of(view).split; !root.empty())
      spots_in(view, root, whole_place, cut_written, spots);
    return spots;
  }

  // The ratios fit gives the docks of a view as the lines so far left it. The one place
  // that says which docks a fit may move: those on the way of the panels it is for, from
  // the desk down to each, which every dock in a half a show gave room again is too, as
  // a panel it gave room is the panel's below it, and those a push moved, and below a
  // seam the line moved, along its axis, where the room it changed leaves a panel under
  // a cell; never another panel's, so a ratio typed or a resize elsewhere stays (F-366).
  // Before it, each panel given room again gets back the place it had as it hid, latest
  // hid first, so where two places overlap, the one that hid first, whose room a divider
  // took meanwhile, gets it back; the panels in the way keep their size and the one whose
  // divider took the room gives it, as push_room says, so the push alone moves another
  // panel's divider: the one that took the room, and those in the way (F-366).
  // The lines' pushes waiting for a room with size are done but for the share of it a
  // seam takes, which they owe (settle).
  std::vector<std::pair<std::string, float>> fitted(const VP::View &written,
                                                    const Fitting &fitting) const {
    std::vector<std::pair<std::string, float>> ratios;
    VP::View pushed = written; // each push read by the next and the fit
    push_places(pushed, fitting.revealed, _room, _font->font.cell, ratios);
    settle(pushed, fitting.owed, _room, _font->font.cell, cut_written, set_ratio, ratios);
    const VP::View &view = pushed;
    const std::string root = outermost_of(view).split;
    if (root.empty())
      return ratios;
    std::vector<std::string> reach = ways_of(view, fitting.panels);
    std::ranges::copy(fitting.moved, std::back_inserter(reach));
    for (const auto &[split, ratio] : ratios)
      reach.push_back(split);
    fit_seams(view,
              root,
              _room,
              _room,
              _font->font.cell,
              cut_written,
              reach,
              moved_since(view, root, fitting.before, cut_written),
              ratios);
    return ratios;
  }

  // Each panel given room again gets back the place it had as it hid, latest hid first,
  // so where two places overlap, the one that hid first gets it back (fitted): pushed in
  // view, a copy, in the room given, and listed; given owed, a room with no size, whose
  // seams' shares the pushes owe (push_room).
  void push_places(VP::View &view,
                   std::span<const Revealed> revealed,
                   const VP_VIEW::Rect &room,
                   glm::uvec2 cell,
                   std::vector<std::pair<std::string, float>> &ratios,
                   std::vector<Owed> *owed = nullptr) const {
    for (auto old = _old_places.rbegin(); old != _old_places.rend(); ++old)
      if (const auto one = std::ranges::find(revealed, old->panel, &Revealed::panel);
          one != revealed.end()) {
        const std::string bar = old->panel + std::string(bar_node);
        push_room(view,
                  bar,
                  {wanted_span(view, bar, *old, 0), wanted_span(view, bar, *old, 1)},
                  one->before,
                  room,
                  cell,
                  cut_written,
                  set_ratio,
                  ratios,
                  owed);
      }
  }

  // Where a panel given room again should reach along an axis, as ratios of the whole:
  // its place once every panel shows, or in the room a maximize holds as keep_places
  // reads it, grown toward the place it had as it hid only as far as that place's length
  // needs, its end first.
  std::pair<float, float> wanted_span(const VP::View &view,
                                      std::string_view bar,
                                      const OldPlace &old,
                                      glm::length_t along) const {
    const auto [low, high] = shown_place(view, bar, along, held_along(view, bar, along));
    const auto [was_low, was_high] = old.spans[along];
    const float length = was_high - was_low;
    if (high - low >= length - 0.5f / ratio_steps) // within the half step ratios round to
      return {low, high};
    const float end = std::max(high, std::min(was_high, low + length));
    return {std::min(low, std::max(was_low, end - length)), end};
  }

  // Where each panel named that shows lies once every panel shows, kept as a line hides
  // it, so a show gives it that room back; a panel the view no longer seats goes, so the
  // list stays as long as the desk (F-366). Along an axis a dock seated in the room a
  // maximize holds shares, in that room as it is, as that maximize's end moves the place
  // with the dock.
  void keep_places(const VP::View &view, std::span<const std::string> panels) {
    const auto shows = [&](std::string_view panel) {
      const std::string bar = std::string(panel) + std::string(bar_node);
      return seating_of(view, bar) && !hidden(view, bar);
    };
    std::erase_if(_old_places, [&](const OldPlace &old) {
      return !seating_of(view, old.panel + std::string(bar_node)) ||
             (std::ranges::find(panels, old.panel) != panels.end() && shows(old.panel));
    });
    for (const std::string &panel : panels)
      if (shows(panel)) {
        const std::string bar = panel + std::string(bar_node);
        _old_places.push_back(
            {.panel = panel,
             .spans = {shown_place(view, bar, 0, held_along(view, bar, 0)),
                       shown_place(view, bar, 1, held_along(view, bar, 1))}});
      }
  }

  // A panel closed, moved, or new under a name one had, gets no place a hide kept for
  // what was there, so a show gives it the room it has, as at its close, not an older
  // one (F-366).
  void forget_place(std::string_view panel) {
    std::erase_if(_old_places, [&](const OldPlace &old) { return old.panel == panel; });
  }

  // After a line seated a panel beside a target, its dock's seam where its place ends,
  // the panels under that place alone give it the room, as they give a shown panel its
  // own back (push_side): one it covers in part gives that part, one it covers whole, or
  // but for least_left, moves past it at its size, to half of the room left there, which
  // the next one gives (moved_past), and every other panel keeps its size (F-366). What
  // hides beside it gives way too (clear_hidden). The fit then gives each panel it moved
  // a cell.
  void make_room(VP::Call &call, const std::string &panel) {
    const VP::View &view = *call.view(_view);
    const std::string bar = panel + std::string(bar_node);
    const std::optional<Seating> seating = seating_of(view, bar);
    if (!seating || !connected(view, seating->split, whole_port))
      return fit(call, {panel}, {});
    const std::string &split = seating->split;
    const glm::length_t along = cut_written(view, split)->along;
    // As the desk lay without the panel: the target in all of its dock's place.
    VP::View without = view;
    set_ratio(without, split, seating->half == 0 ? 0.0f : 1.0f);
    Spots before = spots_of(without);
    clear_hidden(view, *seating, along);
    const std::size_t side = 1 - seating->half; // the panel's end its seam is at
    const bool sized = _room.extent.x > 0 && _room.extent.y > 0;
    VP::View pushed = view;
    std::vector<std::pair<std::string, float>> ratios;
    push_side(pushed,
              bar,
              {along, side},
              seating->ratio,
              before,
              sized ? _room : shares_room,
              sized ? _font->font.cell : glm::uvec2{0, 0},
              {cut_written, set_ratio},
              ratios,
              sized ? nullptr : &_due.owed,
              moved_past(view, bar, {along, side}, seating->ratio, before));
    for (const auto &[moved, ratio] : ratios) {
      send(call, std::format("param set {} ratio {:.3f}", moved, ratio));
      if (!sized && std::ranges::find(_due.moved, moved) == _due.moved.end())
        _due.moved.push_back(moved);
    }
    fit(call, {panel}, {}, std::move(before));
  }

  // How far past the edge of a panel's place a seam may lie and move with those under it:
  // least_left, or, where a panel moved past the edge would keep under half its size, as
  // far as the next seam that leaves it more, so a small panel beside it moves on too
  // and one farther out, with more to give, gives the room (F-366).
  static float moved_past(const VP::View &view,
                          std::string_view bar,
                          std::pair<glm::length_t, std::size_t> along_side,
                          float edge,
                          const Spots &before) {
    const auto [along, side] = along_side;
    const std::vector<std::string> bounds =
        bounds_of(view, bar, along, side, cut_written);
    const Spot *const own = bounds.empty() ? nullptr : spot_of(before, bounds.front());
    if (!own)
      return least_left;
    const float way = side == 1 ? 1.0f : -1.0f;
    const auto inside = [&](float past) {
      return inside_room(
          view, bounds, along, side, {own->at, edge + way * past}, before, cut_written);
    };
    const auto kept = [&](float past) {
      return kept_share(view, inside(past), along, side, {own->at, edge}, cut_written);
    };
    float past = least_left, best = kept(past);
    const auto seams = inside(1.0f);
    for (auto seam = seams.rbegin(); seam != seams.rend() && best < even; ++seam) {
      const float next = way * (seam->first - edge) + 0.5f / ratio_steps;
      if (const float share = next > past ? kept(next) : 0.0f; share > best) {
        past = next;
        best = share;
      }
    }
    return past;
  }

  // What hides in the half beside a panel a line seated there: the ratio each dock keeps
  // and the place each hidden panel had, moved clear of the panel's place, as far as it
  // is long where that covers them whole, so a show gives the panel back its size. One
  // it covers in part moves as far as it covers, but gives that part while a maximize
  // holds, whose end shows them all at once, as if they showed as the line ran (F-366).
  void clear_hidden(const VP::View &view, const Seating &seated, glm::length_t along) {
    const auto [low, high] = place_now(view, seated.split, along);
    const float edge = seated.ratio;
    const bool first = seated.half == 0;
    const float past = first ? edge - low : edge - high; // the way the panel pushes
    const bool all_at_once = maximize_holds(view);
    // How much of what ends at a point past the panel's place it leaves.
    const auto left = [&](float at) { return first ? at - edge : edge - at; };
    Spots docks;
    std::vector<std::string> panels;
    if (const VP::Connection *const other =
            connection_from(view, seated.split, half_ports[1 - seated.half]))
      for (const VP::Endpoint &to : other->to)
        if (to.port == area_port) {
          spots_in(view, to.node, whole_place, cut_written, docks);
          panels_in(view, to.node, panels);
        }
    for (const Spot &dock : docks)
      if (const auto kept = _ratios.find(dock.split);
          !dock.cuts && kept != _ratios.end() && left(kept->second) <= least_left &&
          cut_written(view, dock.split)->along == along)
        kept->second = share_in({0.0f, 1.0f}, kept->second + past);
    for (OldPlace &old : _old_places) {
      auto &[from, to] = old.spans[along];
      float &near = first ? from : to; // its end at the panel, and the other
      float &far = first ? to : from;
      if (left(near) >= 0.0f || std::ranges::find(panels, old.panel) == panels.end())
        continue;
      const bool whole = left(far) <= least_left;
      const float moves = whole ? past : all_at_once ? 0.0f : edge - near;
      far = std::clamp(far + moves, low, high);
      near = whole ? near + past : edge;
    }
  }

  // The seams along an axis a seat holds, counting in the whole, moved in proportion from
  // the place the seat had to the one it has: the ratios to set; a hidden dock's kept
  // ratio and a hidden panel's kept place move so here, as a show gives them back.
  std::vector<std::pair<std::string, float>> rescale_seat(const VP::View &view,
                                                          std::string_view seat,
                                                          glm::length_t along,
                                                          std::pair<float, float> was,
                                                          std::pair<float, float> now) {
    if (was.second <= was.first)
      return {};
    Rescale rescale{.along = along, .was = was, .now = now};
    rescaled(view, seat, _ratios, rescale);
    for (const auto &[split, ratio] : rescale.kept)
      _ratios[split] = ratio;
    for (OldPlace &old : _old_places)
      if (std::ranges::find(rescale.panels, old.panel) != rescale.panels.end())
        old.spans[along] = {rescale.moved(old.spans[along].first),
                            rescale.moved(old.spans[along].second)};
    return std::move(rescale.lines);
  }

  // What brings a node a panel holds to the front: each stack it is in showing the half
  // holding it; read before a line changes the view. A stack the view does not hold, as
  // one only the insides of a component would, stays as it is.
  static std::vector<std::string> fronts(const VP::View &view, const Holder &holder) {
    std::vector<std::string> lines;
    for (const auto &[stack, half] : holder.halves)
      if (const auto node = std::ranges::find(view.nodes, stack, &VP::Node::name);
          node != view.nodes.end() &&
          param_value(*node, shown_switch) != half_ports[half])
        lines.push_back(std::format(
            "param set {}{} {} {}", stack, switch_node, shown_param, half_ports[half]));
    return lines;
  }

  // The dock seating the panel gives its half no room, or, when its other half shows
  // nothing either, the dock's own dock gives the dock none, and so up, so nothing
  // hidden keeps a seam. A panel holding an editor the docking part added, which holds
  // no file, goes with it instead, and so does its button, as nothing in it is kept. A
  // node a panel holds is a tab, as its x names it, and every tab is like the others: a
  // graph or a terminal goes while another of its desk stays, alone where a stack holds
  // it beside another tab, the stack leaving its panel the content beside it; the last
  // hides its panel. Its desk keeps the kind, so what the panel holds lives on hidden,
  // changes and all, its button showing it again, as in a restart or a replay of it
  // (V08).
  void hide(VP::Call &call, const std::string &panel) override {
    hide_panel(call, panel);
    still_maximized(*call.view(_view));
  }

  void close(VP::Call &call, const std::string &panel, bool force) override {
    close_panel(call, panel, force);
    still_maximized(*call.view(_view));
  }

  // A copy the docking part added goes alone. Else its desk lets the kinds a panel is
  // go, every panel of them with its nodes, so they cost nothing, as a desk comes
  // without a kind its panels param leaves out: the copies the docking part added go
  // first, as the desk takes only the nodes its files add (Desks' let_go), and show of
  // the panel adds the kinds back. An editor's changes would go unasked, so they refuse
  // it, but forced (A02).
  void close_panel(VP::Call &call, const std::string &panel, bool force) {
    if (close_copy(call, panel)) {
      forget_place(panel);
      return call.reply(std::format("closed {}, a copy alone: its kind stays", panel));
    }
    const std::vector<std::string> going = kinds_closing(call, panel);
    // Those the view names now, so a close before it in its frame holds (F-402).
    const std::vector<std::string> panels = panels_named(*call.view(_view));
    std::string listed;
    for (const std::string &kind : _kinds)
      if (std::ranges::find(going, kind) == going.end() &&
          std::ranges::find(panels, kind) != panels.end())
        listed.append(listed.empty() ? "" : ",").append(kind);
    if (listed.empty())
      throw std::runtime_error(
          std::format("{} is the last kind of panel its desk holds", VP::joined(going)));
    if (!force && _editors &&
        std::ranges::find(going, kind_of_chain(_editors)) != going.end())
      for (const VP_VIEW::Editor *const editor : *_editors)
        if (owns(editor->name()) && !editor->unsaved().empty())
          throw std::runtime_error(std::format(
              "{} stays, as its editor would go with it, and {}; panel close force "
              "drops them",
              panel,
              editor->unsaved()));
    for (const Seated &seated : _seated)
      if (std::ranges::any_of(going, [&](const std::string &kind) {
            return has_kind(seated.kind, kind);
          }))
        forget_place(seated.panel);
    remove_copies(call, going);
    remove_rooms(call, going);
    send(call, std::format("param set {} {} {}", _name, panels_param, listed));
    call.reply(std::format("closed the {} panel, nodes and all: panel show {} brings it "
                           "back",
                           VP::joined(going),
                           panel));
  }

  // The kinds of its desk a panel is, which panel close lets go; none for a panel no
  // desk's lines add, as a desk's own docking seats. A node a panel holds goes alone or
  // not at all, so a tab's x, which names its node, never takes a whole kind.
  std::vector<std::string> kinds_closing(VP::Call &call, const std::string &panel) const {
    const auto found = std::ranges::find(_seated, panel, &Seated::panel);
    if (found == _seated.end()) {
      const std::optional<Holder> holder = holder_named(call, *call.view(_view), panel);
      throw std::runtime_error(
          holder ? std::format("{} stays, as no other of its kind does; panel close {} "
                               "lets its kind go",
                               panel,
                               holder->panel)
                 : std::format("{} is no panel a dock seats", panel));
    }
    std::vector<std::string> going;
    for (const std::string &kind : _kinds)
      if (nested() && has_kind(found->kind, kind))
        going.push_back(kind);
    if (going.empty())
      throw std::runtime_error(std::format(
          "{} is no kind its desk's lines add, so it stays: panel hide hides it", panel));
    return going;
  }

  // A copy a split or a plus added, named by the panel holding it or, in a stack, by its
  // tab, goes alone. Whether one went; not for a panel holding none, as one its desk's
  // lines add.
  bool close_copy(VP::Call &call, const std::string &panel) {
    const VP::View &view = *call.view(_view);
    std::string seated = panel;
    if (!seating_of(view, panel + std::string(bar_node))) {
      const std::optional<Holder> holder = holder_named(call, view, panel);
      if (holder && !holder->halves.empty() && remove_added(call, view, panel))
        return true;
      if (holder)
        seated = holder->panel;
    }
    const std::optional<Content> held = content_of(view, seated);
    return held && remove_held(call, *held);
  }

  // A panel's content goes: a graph or a terminal while another of its desk stays, a
  // copy of pins, or of an editor, which hands its files on as it goes, changes and all,
  // so nothing is lost. Whether one went.
  bool remove_held(VP::Call &call, const Content &held) {
    const VP::View &view = *call.view(_view);
    if (const VP_VIEW::Editor *const editor = editor_of(held);
        editor && added(editor->name())) {
      remove_copy(call, editor->name(), editors_port);
      return true;
    }
    // One a line of this frame added has bound no operator yet, so no chain's object
    // names it: the view chains it all the same, and a script closing the copy it just
    // split runs as the lines typed frames apart do (V08).
    if (const VP_VIEW::Graph *const graph = graph_of(held);
        graph ? spare(graph->name()) : spare(view, held.tabs.node, graphs_port)) {
      remove_graph(call, held.tabs.node);
      return true;
    }
    if (const VP_VIEW::Terminal *const terminal = terminal_in(held);
        terminal ? spare(terminal->name())
                 : spare(view, held.tabs.node, terminals_port)) {
      remove_copy(call, held.tabs.node, terminals_port);
      return true;
    }
    if (const VP::Node *const pins = node_in(view, held.tabs.node);
        pins && pins->recipe == pins_recipe && owns(pins->name) && _written_read &&
        !node_in(_written, pins->name)) {
      remove_pins(call, pins->name);
      return true;
    }
    return false;
  }

  // The panels the docking part added that seat only kinds a close lets go, as one an
  // editor torn out of a stack went into, go, as the desk lets go only the nodes its
  // files add (Desks' let_go), so none stays behind holding nothing: with the dock
  // seating it, where the docking part added that too; else that dock's half stays
  // empty, where the desk's lines seat the kind as it comes back.
  void remove_rooms(VP::Call &call, std::span<const std::string> going) {
    const auto closing = [&](std::string_view kinds) {
      bool any = false;
      while (!kinds.empty()) {
        const std::size_t comma = std::min(kinds.find(", "), kinds.size());
        if (std::ranges::find(going, kinds.substr(0, comma)) == going.end())
          return false;
        any = true;
        kinds.remove_prefix(std::min(comma + 2, kinds.size()));
      }
      return any;
    };
    std::vector<std::string> rooms;
    for (const Seated &seated : _seated)
      if (_written_read && !node_in(_written, seated.panel) && closing(seated.kind))
        rooms.push_back(seated.panel);
    for (const std::string &room : rooms) {
      if (!feeding(*call.view(_view), room + std::string(bar_node)))
        continue;
      leave(call, room);
      send(call, std::format("node remove keep {}", room));
    }
  }

  // The copies a split or a plus added of the kinds a close lets go, each with what it
  // came with, as pins' previews.
  void remove_copies(VP::Call &call, std::span<const std::string> going) {
    const auto copies = [&](const auto *chain) {
      std::vector<std::string> names;
      if (chain && std::ranges::find(going, kind_of_chain(chain)) != going.end())
        for (const auto *const each : *chain)
          if (owns(each->name()) && added(each->name()))
            names.push_back(each->name());
      return names;
    };
    for (const std::string &editor : copies(_editors))
      remove_copy(call, editor, editors_port);
    for (const std::string &graph : copies(_graphs))
      remove_graph(call, graph);
    for (const std::string &terminal : copies(_terminals))
      if (node_in(*call.view(_view), terminal))
        remove_copy(call, terminal, terminals_port);
    // Pins and decks chain by nothing, so by the kind each was given as it came (F-382).
    std::vector<VP::Node> outputs;
    for (const VP::Node &node : call.view(_view)->nodes)
      if ((node.recipe == pins_recipe || node.recipe == deck_recipe) && owns(node.name) &&
          _written_read && !node_in(_written, node.name) &&
          std::ranges::find(going, param_value(node, kind_param)) != going.end())
        outputs.push_back(node);
    for (const VP::Node &node : outputs)
      if (node.recipe == pins_recipe)
        remove_pins(call, node.name);
      else
        remove_deck(call, node.name);
  }

  // A terminal's own tab leaves its strip while conversations' tabs stay beside it, as
  // its x takes it, the terminal holding their tabs alone; one talking in a conversation
  // lets that one's tab go with it. Whether it went.
  bool take_own_tab(VP::Call &call, const VP::View &view, const std::string &node) {
    const VP_VIEW::Terminal *terminal = nullptr;
    if (_terminals && owns(node))
      for (const VP_VIEW::Terminal *const each : *_terminals)
        if (each->name() == node)
          terminal = each;
    if (!terminal || holds_chats_alone(view, *terminal))
      return false;
    std::vector<std::string> rest = chats_held(view, *terminal);
    const std::string own(terminal->own_in(view));
    const bool talks = std::erase(rest, own) > 0;
    if (rest.empty())
      return false;
    if (talks)
      send(call, chats_line(node, rest));
    if (!own.empty())
      send(call, std::format("param unset {} {}", node, own_param));
    send(call, std::format("param set {} {} {}", node, on_param, chats_alone));
    call.reply(std::format("took the own tab of {}: its conversations' tabs stay", node));
    return true;
  }

  void hide_panel(VP::Call &call, const std::string &panel) {
    const VP::View &view = *call.view(_view);
    if (!seating_of(view, panel + std::string(bar_node))) {
      if (take_own_tab(call, view, panel))
        return;
      const std::optional<Holder> holder = holder_named(call, view, panel);
      if (holder && !holder->halves.empty() && remove_added(call, view, panel))
        return;
      // A tab's x, which names its node and not its panel, takes it away while another
      // of its kind stays, so none pile up hidden; the panel's button, naming the panel,
      // hides it still.
      if (holder)
        if (const std::optional<Content> held = content_of(view, holder->panel);
            held && remove_held(call, *held))
          return call.reply(std::format(
              "closed {}: another of its kind stays, so its x takes it away", panel));
      if (holder)
        return hide_panel(call, holder->panel);
    }
    if (const std::string deck = deck_in(view, panel);
        !deck.empty() && _written_read && !node_in(_written, deck) &&
        held(view, *call.view(""), deck).empty()) {
      remove_deck(call, deck);
      return;
    }
    // An editor's copy holding no file goes, as it holds nothing to keep.
    if (const std::optional<Content> held = content_of(view, panel)) {
      VP_VIEW::Editor *const editor = editor_of(*held);
      if (editor && editor != _editors->back() && editor->count() == 0) {
        remove_copy(call, editor->name(), editors_port);
        return;
      }
    }
    std::vector<Seating> way; // from the panel up, read before a line changes the view
    for (std::optional<Seating> seating = seating_of(view, panel + std::string(bar_node));
         seating;
         seating = seating_of(view, seating->split))
      way.push_back(*seating);
    if (way.empty())
      throw std::runtime_error(std::format("{} is no panel a dock seats", panel));
    keep_places(view, std::span(&panel, 1));
    const std::vector<std::pair<float, float>> was = held_places(view);
    for (const Seating &seating : way) {
      if (seating.gives_none(seating.half))
        return;
      if (!seating.gives_none(1 - seating.half)) {
        _ratios[seating.split] = seating.ratio;
        send(call, std::format("param set {} ratio {}", seating.split, seating.half));
        rescale_held(call, was, nullptr);
        return;
      }
    }
    give_back_hiding(call, way, was);
  }

  // A panel given all the room, as a maximize or hiding each other panel gives it, hides
  // as the x on its tab asks: the docks above it give the others back the room they had,
  // as a second maximize does, and the one seating it gives its other half all of its;
  // the docks seated in the room a maximize held move as its restore moves them, from
  // was, where each lay before the line; each panel then keeps a cell as a show keeps it.
  void give_back_hiding(VP::Call &call,
                        std::span<const Seating> way,
                        std::span<const std::pair<float, float>> was) {
    const VP::View &view = *call.view(_view);
    const std::vector<std::string> hid = hidden_in(view, outermost_of(view).split);
    Spots before = spots_of(view);
    send(call, std::format("param set {} ratio {}", way.front().split, way.front().half));
    for (const Seating &seating : way.subspan(1))
      send(call,
           std::format("param set {} ratio {}",
                       seating.split,
                       kept_ratio(*call.view(_view), seating.split)));
    rescale_held(call, was, &before);
    _maximized = {};
    fit(call, {}, hid, std::move(before));
  }

  // Every dock above the panel gives its half room again: at the ratio it had before it
  // gave none, or halved; but a dock that a dock above it hid gives the panel's half all
  // of it, as what else it holds was hidden before. A node a panel holds shows that
  // panel, each stack it is in showing the half holding it, so a part naming what it
  // shows in finds it after a move took it into another panel. A line to this view, as
  // open's naming where a file goes, finds it in the view as it runs too: a node inside
  // a component, or one handing a port to a node a panel holds. A panel of a kind its
  // desk left out, inside its node, comes back from the desk's lines, as its panels param
  // naming the kind again adds it back, and shows. Then a panel given room again gets
  // back the place it had as it hid: a divider dragged into it meanwhile gives it back,
  // the panels in the way keeping their size, as push_room says; where the show fits, as
  // below, each panel the fit reaches shows at least a cell where the room allows, the
  // seams moved as little as that needs; a seam seated in the room a maximize held keeps
  // its share of the room it gives back.
  void show(VP::Call &call, const std::string &panel) override {
    const VP::View &view = *call.view(_view);
    const std::vector<std::string> hid = hidden_in(view, outermost_of(view).split);
    Spots before = spots_of(view);
    still_maximized(view);
    const std::vector<std::pair<float, float>> was = held_places(view);
    const std::string shown = show_panel(call, panel);
    rescale_held(call, was, &before);
    // A show that gave no panel room again, of a panel with its cell, as each file the
    // editor opens sends, moves nothing, so a ratio typed small stays (F-366); one
    // naming a node a panel holds fits that panel (F-366).
    if (const VP::View &now = *call.view(_view);
        !revealed_in(now, hid).empty() || !has_cell(now, shown))
      fit(call, {shown}, hid, std::move(before));
    still_maximized(*call.view(_view));
  }

  // The panel it showed: the one holding a node named, as a file opened shows its editor.
  std::string show_panel(VP::Call &call, const std::string &panel) {
    const VP::View &view = *call.view(_view);
    std::vector<Seating> way; // from the panel up, read before a line changes the view
    for (std::optional<Seating> seating = seating_of(view, panel + std::string(bar_node));
         seating;
         seating = seating_of(view, seating->split))
      way.push_back(*seating);
    std::optional<Holder> holder = way.empty() ? holder_of(view, panel) : std::nullopt;
    if (way.empty() && !holder && &call.view() == &view)
      holder = holder_unfolded(call.unfolded(), panel);
    if (holder) {
      for (const std::string &line : fronts(view, *holder))
        send(call, line);
      return show_panel(call, holder->panel);
    }
    if (way.empty() && unseated(view, panel) && find_place(call, panel))
      return show_panel(call, panel);
    // A close this frame, or the one before, left the panel standing till its desk's
    // next cook: its kind named again, it stays, and shows as any other (F-402).
    if (const std::string_view kind = kind_of(top_of(_parent, panel));
        nested() && owns(panel) &&
        (way.empty() ? left_out(view, kind) : closed(view, kind))) {
      send(call, adding(panels_named(view), kind));
      if (way.empty())
        return panel;
    }
    if (way.empty())
      throw std::runtime_error(
          std::format("{} is no panel a dock seats, nor a node one holds", panel));
    for (auto seating = way.begin(); seating != way.end(); ++seating) {
      if (!seating->gives_none(seating->half))
        continue;
      const bool above = std::any_of(seating + 1, way.end(), [](const Seating &up) {
        return up.gives_none(up.half);
      });
      const float ratio = above ? (seating->half == 0 ? 1.0f : 0.0f)
                          : std::erase(_emptied, seating->split) > 0
                              ? back_ratio(*call.view(_view), *seating)
                              : kept_ratio(*call.view(_view), seating->split);
      send(call, std::format("param set {} ratio {}", seating->split, ratio));
    }
    return panel;
  }

  // The ratio a dock takes as a kind its desk let go comes back into the half its close
  // left empty: the one it kept, as a show gives a panel its size back. But the panel
  // beside it had the half's room meanwhile, and a dock made or moved there since counted
  // none of it for the kind (shown_place), so the old size may reach that panel's far
  // seam: where it would leave the panel a sliver, as a drop counts one (least_left), the
  // two halve that panel's room instead, and a kind back squashes none.
  float back_ratio(const VP::View &view, const Seating &seating) const {
    const float kept = kept_ratio(view, seating.split);
    const std::optional<Cut> cut = cut_written(view, seating.split);
    const VP::Connection *const beside =
        connection_from(view, seating.split, half_ports[1 - seating.half]);
    if (!cut || !beside || !connected(view, seating.split, whole_port))
      return kept;
    const bool low = seating.half == 0; // the panel comes back at the place's low end
    const auto [from, to] = shown_place(view, seating.split, cut->along);
    float seam = low ? to : from;
    for (const VP::Endpoint &end : beside->to)
      if (end.port == area_port) {
        const float near = near_seam(view, end.node, cut->along, low, low ? to : from);
        seam = low ? std::min(seam, near) : std::max(seam, near);
      }
    if ((low ? seam - kept : kept - seam) >= least_left)
      return kept;
    return std::round(((low ? from : to) + seam) / 2.0f * ratio_steps) / ratio_steps;
  }

  // Where the panel at a seat's low end, or at its high, stops along an axis: the
  // nearest seam there of the docks the seat holds, as ratios of the whole they count
  // in; the far end given where none lies between. Docks cut the other way have a panel
  // each at that end, so the nearer of theirs; a dock giving a half none has no seam,
  // and its other half is at the end.
  float near_seam(const VP::View &view,
                  std::string_view seat,
                  glm::length_t along,
                  bool low,
                  float far,
                  std::size_t depth = 0) const {
    const std::optional<Cut> cut = cut_written(view, seat);
    if (!cut || depth > view.connections.size())
      return far;
    const bool cuts = cut->along == along && cut->ratio > 0.0f && cut->ratio < 1.0f &&
                      connected(view, seat, whole_port);
    float near =
        cuts ? (low ? std::min(far, cut->ratio) : std::max(far, cut->ratio)) : far;
    for (std::size_t half = 0; half < half_ports.size(); ++half) {
      // Along the axis only the half at that end is there, the one with room where the
      // other has none; across it, both are.
      if (cut->along == along && (cuts ? half != (low ? 0u : 1u)
                                       : Seating{.ratio = cut->ratio}.gives_none(half)))
        continue;
      if (const VP::Connection *const seated =
              connection_from(view, seat, half_ports[half]))
        for (const VP::Endpoint &end : seated->to)
          if (end.port == area_port) {
            const float inner = near_seam(view, end.node, along, low, near, depth + 1);
            near = low ? std::min(near, inner) : std::max(near, inner);
          }
    }
    return near;
  }

  // The panels are its own view's, whichever view the line addressed, and every edit
  // names that view, in one group. Into another panel's middle a panel merges whole, and
  // into its own it gets a new tab; at an edge, a panel holding one content moves whole,
  // beside the target, a panel or a dock, and one holding several, as a stack, lets go of
  // the one it shows, which goes into a panel of its own beside it. A node a panel holds,
  // as a desk, moves as that panel, or out of the stack holding it, though it hides.
  void move(VP::Call &call) override {
    std::string panel(call.arguments()[0]);
    std::string target(call.arguments()[1]);
    const std::string side(call.arguments()[2]);
    if (side != middle && std::ranges::find(sides, side) == sides.end())
      throw std::runtime_error(
          std::format("side {}: left, right, top, bottom or middle of {}", side, target));
    // A target a panel holds, as a desk, is that panel; a dock inside it, as a desk's
    // outermost, stays a dock, beside which a drop at the desk's edge goes.
    if (const VP::View &view = *call.view(_view); !dock_named(view, target))
      if (const std::optional<Holder> held = holding(view, target))
        target = held->panel;
    // Only among its own, so no panel sits in another docking's tree, as one desk's in
    // another's, which a close of either would cut out of the middle.
    if (!owns(target))
      throw std::runtime_error(
          std::format("{} moves beside or into a panel {} seats, or beside one of its "
                      "docks, not {}; ls lists the nodes",
                      panel,
                      _name,
                      target));
    // For this line alone, however it ends.
    const struct Sharing {
      std::optional<float> &share;
      ~Sharing() {
        share.reset();
      }
    } sharing{_share};
    if (call.arguments().size() > 3)
      _share = share_of(call.arguments()[3], side);
    // A node named beside the panel holding it is that node, whatever tab its panel
    // shows: a terminal so named gains one more, as cli new sends, where its panel so
    // named hands over the conversation's tab it shows.
    bool named = false;
    if (const std::optional<Holder> holder = holding(*call.view(_view), panel)) {
      if (side == middle && holder->panel == target)
        return; // there already
      if (!holder->halves.empty())
        return move_held(call, *holder, target, side);
      named = holder->panel == target;
      panel = holder->panel;
    }
    // Before a deck's view moves too, which seats a panel in the target's place.
    check_target(call, panel, target, side);
    if (side == middle) {
      if (panel == target)
        add_tab(call, panel);
      else
        merge(call, panel, target);
      order_docks(call);
      return;
    }
    if (move_output(call, panel, target, side)) {
      order_docks(call);
      return;
    }
    const VP::View &view = *call.view(_view);
    const VP::View &top = *call.view("");
    const VP::Connection *const into = feeding(view, panel + std::string(bar_node));
    const std::optional<Content> held = content_of(view, panel);
    const VP_VIEW::Graph *const graph = held ? graph_of(*held) : nullptr;
    const VP_VIEW::Terminal *const terminal = held ? terminal_in(*held) : nullptr;
    const bool alone = !several(view, top, panel);
    // A conversation's tab shown goes alone; but a terminal holding one alone, which it
    // would leave empty, moves whole.
    const bool chat_shown =
        !named && terminal && terminal->shown() > 0 &&
        !(holds_chats_alone(view, *terminal) && chats_held(view, *terminal).size() == 1);
    // A terminal alone in its panel with no conversation's tab to hand over gains one
    // more beside it, as a graph gains a copy.
    const bool more = terminal && panel == target && !chat_shown && alone;
    if (panel == target && !graph && !terminal && alone)
      throw std::runtime_error(std::format(
          "{} splits beside itself only holding several, the one it shows leaving it, "
          "holding a graph or a terminal, one more coming beside it, a terminal showing "
          "a conversation's tab, as ai #3, handing that over, or holding a deck or pins",
          panel));
    if (!into || !into->from.node.ends_with(split_node) || !held)
      throw std::runtime_error(
          std::format("{} is no panel a dock seats; ls lists the nodes", panel));
    if (VP_VIEW::Editor *const editor = editor_of(*held); editor && editor->count() > 1) {
      move_file(call, *editor, panel, target, side);
    } else if (graph && panel == target) {
      split(call, graph->name(), panel, side);
    } else if (chat_shown) {
      move_chat(call, *terminal, panel, target, side);
    } else if (more) {
      split_terminal(call, *terminal, panel, side);
    } else if (!stack_of(view, *held).empty()) {
      seat_new(call, unstack(call, panel), panel, target, side);
    } else {
      move_beside(call, panel, target, side);
    }
    order_docks(call);
  }

  // A target is a panel a dock seats, which a panel goes beside or into, or a dock, which
  // it goes beside, as it holds no tabs. Into a panel goes only what is of its kind, so
  // no strip shows the tabs of two kinds, as a project's beside the graph's.
  void check_target(VP::Call &call,
                    const std::string &panel,
                    const std::string &target,
                    std::string_view side) {
    const VP::View &view = *call.view(_view);
    const bool dock = dock_named(view, target);
    const bool empty = !dock && holds_nothing(view, target);
    if (!feeding(view, seat_of(view, target)) ||
        (!dock && !empty && !content_of(view, target)))
      throw std::runtime_error(
          std::format("{} moves beside or into another panel a dock seats, or beside a "
                      "dock, not {}; ls lists the nodes",
                      panel,
                      target));
    // Beside a hidden panel, or a dock a hide gives none, the seam would take a share of
    // no room, and that half get none as it shows (F-366); a dock holding no panel, as
    // one whose panels a close let go, has none to show.
    if (const std::string seat = seat_of(view, target);
        side != middle && hidden(view, seat)) {
      const std::string shows = first_panel(view, seat);
      throw std::runtime_error(
          shows.empty()
              ? std::format("{} holds no panel, so {} gets no room beside it: move it "
                            "beside a panel that shows",
                            target,
                            panel)
              : std::format("{} is hidden, so {} gets no room beside it: panel show {} "
                            "first",
                            target,
                            panel,
                            shows));
    }
    if (side != middle || panel == target || empty)
      return;
    if (dock)
      throw std::runtime_error(std::format("{} is a dock, which holds no tabs: {} goes "
                                           "beside it, left, right, top or bottom",
                                           target,
                                           panel));
    // A manifest that reads not leaves each panel its name's kind, as start names it.
    read_written(call.files());
    const std::string kind = VP::joined(kinds_of(view, panel));
    const std::string into = VP::joined(kinds_of(view, target));
    if (!kind.empty() && kind != into)
      throw std::runtime_error(std::format("{} holds {} and {} holds {}, and a panel "
                                           "holds one kind: it goes beside, left, "
                                           "right, top or bottom, not into it",
                                           panel,
                                           kind,
                                           target,
                                           into));
  }

  // At an edge, an output panel's pin or view goes, as a tab of its own, into a panel of
  // its own beside the target; beside itself, one showing its project alone, or pins of
  // their own their one pin, gets an empty output panel beside it, which graph pin fills.
  // False for a move of the panel whole, as any other panel's.
  bool move_output(VP::Call &call,
                   const std::string &panel,
                   const std::string &target,
                   std::string_view side) {
    const VP::View &view = *call.view(_view);
    if (side == middle)
      return false;
    const bool itself = panel == target;
    const std::string deck = deck_in(view, panel);
    if (const std::string pins = pinned_in(view, panel); !pins.empty()) {
      const VP::Node &node = *node_in(view, pins);
      if (itself && deck.empty() &&
          split_names(param_value(node, holds_param)).size() < 2)
        add_pins(
            call, std::string(param_value(node, project_param)), {}, panel, panel, side);
      else
        move_pin(call, pins, panel, target, side);
      return true;
    }
    if (deck.empty())
      return false;
    if (held(view, *call.view(""), deck).size() >= 2) {
      move_view(call, deck, panel, target, side);
      return true;
    }
    if (!itself)
      return false;
    const std::string project(param_value(*node_in(view, deck), project_param));
    add_pins(call, project, {}, panel, panel, side);
    return true;
  }

  // A tab of the panel's kind, as its plus adds one, showing, stacked with what it holds:
  // a copy of the graph it shows; in a terminal a new
  // conversation's, as its line starting one, ai /new, makes, never a second terminal, so
  // a tab is in one place; in an editor a file with no name yet; each taking the keys;
  // in an output panel empty pins, which graph pin fills.
  void add_tab(VP::Call &call, const std::string &panel) {
    const VP::View &view = *call.view(_view);
    const std::optional<Content> shown = shown_content(view, panel);
    const VP_VIEW::Graph *const graph = shown ? graph_of(*shown) : nullptr;
    const VP_VIEW::Terminal *const terminal = shown ? terminal_in(*shown) : nullptr;
    const VP_VIEW::Editor *const editor = shown ? editor_of(*shown) : nullptr;
    const std::string pins = pins_of(view, panel);
    const std::string kept = pins.empty() ? deck_in(view, panel) : pins;
    if (graph) {
      split(call, graph->name(), panel, middle);
    } else if (terminal && !terminal->new_chat_line().empty()) {
      // To the view current, as a line typed there goes, whose conversation it starts,
      // once the keys reach the terminal, which its tab comes to: a focus line moves them
      // the frame after.
      if (!_typed || _typed->focus == terminal->name()) {
        call.commands().send(terminal->new_chat_line());
      } else {
        _fronting = Fronting{.reader = terminal->name(),
                             .from = _typed->focus,
                             .line = terminal->new_chat_line()};
        send(call, std::format("focus {}", terminal->name()));
      }
    } else if (editor) {
      send(call, std::format("tab new {}", editor->name()));
      send(call, std::format("focus {}", editor->name()));
    } else if (!kept.empty()) {
      const std::string project(param_value(*node_in(view, kept), project_param));
      add_pins(call, project, {}, panel, panel, middle);
    } else {
      throw std::runtime_error(std::format(
          "{} takes no new tab: a panel holding a graph, a terminal, an editor, a "
          "deck or pins takes one",
          panel));
    }
  }

  // Whether a panel takes a new tab of its kind, as add_tab makes one.
  bool adds_tab(const VP::View &view, std::string_view panel) const {
    if (!pins_of(view, panel).empty() || !deck_in(view, panel).empty())
      return true;
    const std::optional<Content> shown = shown_content(view, panel);
    const VP_VIEW::Terminal *const terminal = shown ? terminal_in(*shown) : nullptr;
    return shown && (graph_of(*shown) || editor_of(*shown) ||
                     (terminal && !terminal->new_chat_line().empty()));
  }

  // The content a panel shows, through each stack the half it shows; none for none.
  std::optional<Content> shown_content(const VP::View &view,
                                       std::string_view panel) const {
    std::optional<Content> content = content_of(view, panel);
    for (std::string stack; content && !(stack = stack_of(view, *content)).empty();)
      content = half_of(
          view,
          stack,
          param_value(*node_in(view, stack), shown_switch) == half_ports[1] ? 1 : 0);
    return content;
  }

  // A content made for a panel goes beside the target, at the side given, in a panel of
  // its own, or into its middle, stacked with what it holds, as a tab of its strip.
  void seat_or_join(VP::Call &call,
                    const Content &content,
                    const std::string &panel,
                    const std::string &target,
                    std::string_view side) {
    if (side == middle)
      join(call, content, target);
    else
      seat_new(call, content, panel, target, side);
  }

  // A panel dropped in another's middle merges into it, every tab it holds going there:
  // a terminal a split added hands its conversations' tabs to the terminal there, and
  // pins a move added hand theirs to the pins there, and each goes, so a split folds
  // back; a terminal dropped onto one a split added takes that one's the same way, so
  // the fold leaves one terminal, its output kept, either way it was dragged, not two
  // tabs of one label, the one the split added showing nearly nothing; any other
  // content, a stack whole, joins the target's in a stack, under one strip of tabs.
  void merge(VP::Call &call, const std::string &panel, const std::string &target) {
    const VP::View &view = *call.view(_view);
    const std::optional<Content> held = content_of(view, panel);
    const std::optional<Content> there = content_of(view, target);
    if (!held || (!there && !holds_nothing(view, target)))
      throw std::runtime_error(
          std::format("{} holds nothing to merge into {}", panel, target));
    if (!there) {
      const Content going = *held;
      if (seating_of(view, panel + std::string(bar_node)))
        leave(call, panel);
      send(call, std::format("node remove keep {}", panel));
      return fill(call, going, target);
    }
    VP_VIEW::Terminal *const terminal = terminal_in(*held);
    if (VP_VIEW::Terminal *const taking = terminal_in(*there); terminal && taking) {
      if (added(terminal->name()))
        return fold_terminal(call, *terminal, *taking);
      if (added(taking->name()))
        return fold_terminal(call, *taking, *terminal);
    }
    if (const VP::Node *const pins = node_in(view, held->tabs.node);
        pins && pins->recipe == pins_recipe && owns(pins->name) &&
        !node_in(_written, pins->name))
      if (const std::string into = pins_of(view, target); !into.empty()) {
        fold_pins(call, pins->name, into);
        return;
      }
    const Content going = *held;
    if (seating_of(view, panel + std::string(bar_node)))
      leave(call, panel);
    send(call, std::format("node remove keep {}", panel));
    join(call, going, target);
  }

  // Whether a panel's bar leaves it no strip, as the view as edited holds its size on
  // the panel's own node, or on its bar's as it runs.
  static bool stripless(const VP::View &view, std::string_view panel) {
    const VP::Node *const own = node_in(view, panel);
    const VP::Node *const bar = node_in(view, std::string(panel) + std::string(bar_node));
    return (own && param_value(*own, "bar.size") == "0") ||
           (bar && param_value(*bar, "size") == "0");
  }

  // Whether a node is a panel holding nothing, as the one a docking seats desks in
  // before the first comes.
  static bool holds_nothing(const VP::View &view, std::string_view panel) {
    const VP::Node *const node = node_in(view, panel);
    return node && node->recipe == panel_recipe && !content_of(view, panel);
  }

  // A panel holding nothing holds the content: its room, and its tabs in place of what
  // fed the panel's while it held nothing, which goes on feeding the rest it fed.
  void fill(VP::Call &call, const Content &content, const std::string &target) {
    const std::string_view name = content_name(content);
    const std::string tabs = target + std::string(tabs_node);
    const std::string hit = target + std::string(hit_node);
    if (const VP::Connection *const fed =
            connection_into(*call.view(_view), tabs, items_port)) {
      VP::Connection rest = *fed; // copied: each edit replaces the view
      std::erase_if(rest.to, [&](const VP::Endpoint &to) {
        return (to.node == tabs || to.node == hit) && to.port == items_port;
      });
      send(call, std::format("disconnect {}", rest.name));
      if (!rest.to.empty())
        connect(call, rest);
    }
    connect(call,
            {.name = free_name(call, std::format("{}-area", name)),
             .from = {target + std::string(bar_node), std::string(rest_port)},
             .to = content.area});
    connect(call,
            {.name = free_name(call, std::format("{}-{}", name, tabs_port)),
             .from = content.tabs,
             .to = {{tabs, std::string(items_port)}, {hit, std::string(items_port)}}});
  }

  // A terminal a split added goes, the terminal taking its conversations' tabs after its
  // own, with what they show, and showing the one it showed, and the keys going there if
  // it had them.
  void
  fold_terminal(VP::Call &call, VP_VIEW::Terminal &terminal, VP_VIEW::Terminal &taking) {
    // Copied first: each edit replaces the view, and binds the terminals anew.
    const std::string leaving = terminal.name();
    const std::string took = taking.name();
    const std::size_t chat = terminal.shown();
    const std::string showing = chat > 0 ? terminal.chat_line(chat) : std::string();
    const VP::View &view = *call.view(_view);
    const std::vector<std::string> had = chats_held(view, taking);
    std::vector<std::string> chats = had;
    for (std::string &each : chats_held(view, terminal))
      if (std::ranges::find(chats, each) == chats.end())
        chats.push_back(std::move(each));
    const bool typed_here = _typed && _typed->focus == leaving;
    hand_drafts(call, terminal, taking, chats_held(view, terminal));
    taking.take_tabs(terminal);
    if (chats != had) // one holding no conversation's tab, as cli new adds, hands none
      send(call, chats_line(took, chats));
    remove_copy(call, leaving, terminals_port);
    if (chat > 0)
      _showing = {.line = showing, .binds = _binds};
    if (typed_here)
      send(call, std::format("focus {}", took));
  }

  // Pins a move added go, the pins taking theirs after their own, each once, and showing
  // the one they showed.
  void fold_pins(VP::Call &call, const std::string pins, const std::string &into) {
    // Copied first: each edit replaces the view these point into.
    const VP::View &view = *call.view(_view);
    const VP::Node &node = *node_in(view, pins);
    const std::string shown(param_value(node, shown_param));
    std::vector<std::string> taking =
        split_names(param_value(*node_in(view, into), holds_param));
    for (const std::string &pin : split_names(param_value(node, holds_param)))
      if (std::ranges::find(taking, pin) == taking.end())
        taking.push_back(pin);
    remove_pins(call, pins);
    if (!taking.empty())
      send(call,
           std::format("param set {} {} {}", into, holds_param, joined_names(taking)));
    if (!shown.empty())
      send(call, std::format("param set {} {} {}", into, shown_param, shown));
  }

  // The pins a panel's content reaches, shown or not, as the output panel's behind its
  // switch; empty for none. Only pins this docking owns, as deck_in.
  std::string pins_of(const VP::View &view, std::string_view panel) const {
    for (const VP::Node &node : view.nodes)
      if (node.recipe == pins_recipe && owns(node.name) && holds(view, panel, node.name))
        return node.name;
    return {};
  }

  // Every dock listed before the panels, each after the dock seating it, from the
  // outermost down: a dock draws the ground over its whole area, which covers the seam of
  // a dock inside it drawn before it, as one a move put inside a dock listed after it.
  // As node moves, which the kept file names, so a restart lists them so too.
  void order_docks(VP::Call &call) {
    const VP::View &view = *call.view(_view);
    std::vector<std::string> docks;
    std::size_t first_panel = view.nodes.size();
    if (const VP::Connection *const root = room_of(view))
      for (const VP::Endpoint &to : root->to)
        if (to.node != _name)
          nest(view, to, docks, first_panel);
    const auto listed = [&](std::string_view node) {
      return std::ranges::find(view.nodes, node, &VP::Node::name) - view.nodes.begin();
    };
    if (first_panel == view.nodes.size() || docks.empty() ||
        (std::ranges::is_sorted(docks, {}, listed) &&
         static_cast<std::size_t>(listed(docks.back())) < first_panel))
      return;
    const std::string before =
        view.nodes[first_panel].name; // each edit replaces the view
    for (const std::string &dock : docks)
      send(call, std::format("node move {} {}", dock, before));
  }

  // The docks a Rect reaches, a dock before those its halves seat, the first half's
  // before the second's, and where the view lists the first panel they seat.
  void nest(const VP::View &view,
            const VP::Endpoint &end,
            std::vector<std::string> &docks,
            std::size_t &first_panel) const {
    if (end.port != area_port)
      return;
    if (end.node.ends_with(split_node)) {
      docks.push_back(end.node.substr(0, end.node.size() - split_node.size()));
      for (const std::string_view half : half_ports)
        if (const VP::Connection *const seated = connection_from(view, end.node, half))
          for (const VP::Endpoint &to : seated->to)
            nest(view, to, docks, first_panel);
    } else if (end.node.ends_with(bar_node)) {
      const std::string_view panel =
          std::string_view(end.node).substr(0, end.node.size() - bar_node.size());
      first_panel = std::min(
          first_panel,
          static_cast<std::size_t>(std::ranges::find(view.nodes, panel, &VP::Node::name) -
                                   view.nodes.begin()));
    }
  }

  // The dock seating the panel moves with it: its other half takes its place, and it
  // takes the target's place, its halves the two, so every dock stays listed before the
  // panels whose ground it draws first, and a connection is named for what it seats, as
  // the manifest's own are. Beside the dock seating it, the panel goes beside what that
  // dock seats beside it, in the share beside a dock. A share the line gives is of the
  // dock's place after the move once every panel shows, as the desks' lines count it;
  // with none, as a drop sends, the panel is as long as the drop's preview lit, a share
  // of the target's place as it lay before, so the room the panel leaves goes to the
  // target, not to both. In the room a maximize holds each is of the place as it is now,
  // and the maximize's restore moves the seam to the same share of that room once every
  // panel shows (F-366). Only the panels under its place give it the room (make_room).
  void move_beside(VP::Call &call,
                   const std::string &panel,
                   const std::string &target,
                   std::string_view side) {
    const VP::View &view = *call.view(_view);
    const Outermost outermost = outermost_of(view);
    still_maximized(view);
    const VP::Connection *const into = feeding(view, panel + std::string(bar_node));
    const std::string split = into->from.node;
    const std::string_view other =
        into->from.port == half_ports[0] ? half_ports[1] : half_ports[0];
    const VP::Connection *const rest = connection_from(view, split, other);
    const VP::Connection *const above = feeding(view, split);
    // Alone in a dock its desk's lines add, as the panel beside it closed: that dock
    // stays, both halves empty, for the kinds those lines seat there (F-381).
    if (!rest && above && split != seat_of(view, target)) {
      forget_place(panel);
      send(call, std::format("disconnect {}", into->name));
      return dock_in(call, panel, target, side);
    }
    if (!rest || !above)
      throw std::runtime_error(
          std::format("{} seats {} alone, or has no Rect", split, panel));
    forget_place(panel);
    // The maximized panel moved out of the room its maximize holds, its dock with it,
    // hands the maximize on as leaving does: to the first panel taking its place.
    const std::string heir =
        panel == _maximized.panel ? first_panel(view, rest->to.front().node) : "";
    const float ratio = ratio_for(view, target, side);
    const std::string beside =
        split == seat_of(view, target) ? seated_by(rest->to.front().node) : target;
    const std::string seat = seat_of(view, beside);
    const bool across = side == "left" || side == "right";
    const glm::length_t along = across ? 0 : 1;
    const bool held = held_room(view, seat);
    const bool first = side == "left" || side == "top";
    const auto [low, high] = place_now(view, seat_of(view, target), along);
    const float lit = (first ? ratio : 1.0f - ratio) * (high - low);
    // Copied first: each edit replaces the view these point into.
    const VP::Connection into_panel = *into, into_target = *feeding(view, seat),
                         into_rest = *rest, into_split = *above;
    const bool sibling = into_target.name == into_rest.name;
    send(call, std::format("disconnect {}", into_panel.name));
    send(call, std::format("disconnect {}", into_rest.name));
    if (!sibling) {
      send(call, std::format("disconnect {}", into_split.name));
      send(call, std::format("disconnect {}", into_target.name));
      reseat(call, into_split, split, into_rest.to.front());
      reseat(call, into_target, seat, {split, std::string(area_port)});
    }
    seat_halves(call, split, panel, beside, side);
    send(call, std::format("param set {} axis {}", split, across ? "x" : "y"));
    // In a whole, of its place read as the lines left it.
    const VP::View &moved = *call.view(_view);
    const auto [from, to] = place_now(moved, split, along);
    send(call,
         std::format("param set {} ratio {:.3f}",
                     split,
                     !connected(moved, split, whole_port) ? ratio
                     : _share ? in_shown(moved, split, along, ratio, held)
                              : share_in({0.0f, 1.0f}, first ? from + lit : to - lit)));
    keep_outermost(call, outermost);
    hold_seated(*call.view(_view), panel, along, held);
    if (!heir.empty() && !maximize_holds(*call.view(_view)))
      _maximized.panel = heir;
    make_room(call, panel);
  }

  // The split the docking's room feeds, its outermost dock's, and that room's name.
  struct Outermost {
    std::string split;
    std::string room;
  };
  Outermost outermost_of(const VP::View &view) const {
    if (const VP::Connection *const room = room_of(view))
      for (const VP::Endpoint &to : room->to)
        if (to.port == area_port && to.node.ends_with(split_node))
          return {.split = to.node, .room = room->name};
    return {};
  }

  // The dock the docking's room fed stays its outermost, as a desk's lines seat the desk
  // in it and the desks part its room as it comes back, which its desk.log leaves to it:
  // a move that seated another there swaps the two, each taking the other's seat, halves
  // and split, so the panels show as the move left them, and the room keeps its name.
  void keep_outermost(VP::Call &call, const Outermost &was) {
    const VP::View &view = *call.view(_view);
    const std::string now = outermost_of(view).split;
    if (was.split.empty() || now.empty() || now == was.split ||
        !dock_named(view, seated_by(was.split)) || !dock_named(view, seated_by(now)))
      return;
    const auto swapped = [&](const std::string &node) {
      return node == was.split ? now : node == now ? was.split : node;
    };
    const auto half = [&](const VP::Endpoint &from) {
      return swapped(from.node) != from.node &&
             std::ranges::find(half_ports, from.port) != half_ports.end();
    };
    const auto seats = [&](const VP::Endpoint &to) {
      return to.port == area_port && swapped(to.node) != to.node;
    };
    // Copied first: each edit replaces the view these point into.
    std::vector<VP::Connection> moving;
    for (const VP::Connection &connection : view.connections)
      if (half(connection.from) || std::ranges::any_of(connection.to, seats))
        moving.push_back(connection);
    // A dock is one node here, its split's params its own, as split.ratio, else the
    // split's own: x and half.
    const std::array<std::string, 2> splits{was.split, now};
    std::array<std::string, 2> axes, ratios;
    for (std::size_t at = 0; at < splits.size(); ++at) {
      const VP::Node &node = *node_in(view, seated_by(splits[at]));
      const std::string_view axis = param_value(node, "split.axis");
      const std::string_view ratio = param_value(node, "split.ratio");
      axes[at] = axis.empty() ? "x" : axis;
      ratios[at] = ratio.empty() ? "0.5" : ratio;
    }
    const std::string room = room_of(view)->name;
    for (const VP::Connection &connection : moving)
      send(call, std::format("disconnect {}", connection.name));
    for (VP::Connection connection : moving) {
      const auto into = std::ranges::find_if(connection.to, seats);
      if (half(connection.from))
        connection.from.node = swapped(connection.from.node);
      for (VP::Endpoint &to : connection.to)
        if (seats(to))
          to.node = swapped(to.node);
      if (connection.name == room && !named(*call.view(_view), was.room))
        connection.name = was.room;
      else if (connection.name != room && into != connection.to.end())
        connection.name = free_name(call, short_name(seated_by(into->node)));
      connect(call, connection);
    }
    for (std::size_t at = 0; at < splits.size(); ++at) {
      send(call, std::format("param set {} axis {}", splits[at], axes[1 - at]));
      send(call, std::format("param set {} ratio {}", splits[at], ratios[1 - at]));
    }
    const auto kept = _ratios.extract(was.split);
    const auto other = _ratios.extract(now);
    if (!kept.empty())
      _ratios[now] = kept.mapped();
    if (!other.empty())
      _ratios[was.split] = other.mapped();
    // The maximize's record names docks so too, each by the place it holds (F-366).
    for (std::string &split : _maximized.splits)
      split = swapped(split);
    for (std::string &split : _maximized.hid)
      split = swapped(split);
    for (HeldDock &dock : _maximized.seated)
      dock.split = swapped(dock.split);
    // And so does a fit waiting for a room: where each seam lay, which the pushes moved,
    // and what they owe.
    for (Spot &spot : _due.before)
      spot.split = swapped(spot.split);
    for (std::string &split : _due.moved)
      split = swapped(split);
    for (Owed &owed : _due.owed)
      owed.split = swapped(owed.split);
  }

  // A split's halves seat the panel and the target, the panel at the side given, each by
  // its seat, a panel's bar or a dock's split.
  void seat_halves(VP::Call &call,
                   const std::string &split,
                   const std::string &panel,
                   const std::string &target,
                   std::string_view side) {
    const bool first = side == "left" || side == "top";
    const std::array halves_of{first ? panel : target, first ? target : panel};
    for (std::size_t at = 0; at < halves_of.size(); ++at)
      connect(
          call,
          {.name = free_name(call, short_name(halves_of[at])),
           .from = {split, std::string(half_ports[at])},
           .to = {{seat_of(*call.view(_view), halves_of[at]), std::string(area_port)}}});
  }

  // The dock seating the panel goes, its other half taking its place. One its desk's
  // lines add stays, its half empty, which gets none of its room: those lines seat
  // their kind there as it comes back, and the desks part a desk's room in its root.
  void leave(VP::Call &call, const std::string &panel) {
    const VP::View &view = *call.view(_view);
    const std::string split = feeding(view, panel + std::string(bar_node))->from.node;
    const std::string_view half = feeding(view, panel + std::string(bar_node))->from.port;
    const VP::Connection *const rest = connection_from(
        view, split, half == half_ports[0] ? half_ports[1] : half_ports[0]);
    // A maximized panel leaving hands the maximize to the first panel of the dock's other
    // half, as the docks it listed are on that one's way, so its end still moves the
    // docks seated in its room; a dock its desk's lines add too, which stays (F-366).
    if (panel == _maximized.panel && rest)
      _maximized.panel = first_panel(view, rest->to.front().node);
    if (_written_read && node_in(_written, parent_of(split)))
      return;
    const VP::Connection *const above = feeding(view, split);
    if (!rest || !above)
      throw std::runtime_error(
          std::format("{} seats {} alone, or has no Rect", split, panel));
    const VP::Connection seats = *above;
    const VP::Endpoint kept = rest->to.front();
    send(call, std::format("node remove keep {}", parent_of(split)));
    if (named(*call.view(_view), seats.name))
      send(call, std::format("disconnect {}", seats.name));
    reseat(call, seats, split, kept);
  }

  // The stack the panel holds goes, the content it hid taking its place in the panel;
  // the content it showed, which it returns, is left unconnected, for its new place.
  Content unstack(VP::Call &call, const std::string &panel) {
    const VP::View &view = *call.view(_view);
    const std::string stack = stack_of(view, *content_of(view, panel));
    return let_go(call, stack, shown_of(view, stack));
  }

  // A stack lets go of a half's content, which it returns unconnected, for its new
  // place: the other half's takes the stack's place, its room and its tabs, in a panel or
  // in a stack's half.
  Content let_go(VP::Call &call, const std::string &stack, std::size_t half) {
    const VP::View &view = *call.view(_view);
    const std::optional<Content> going = half_of(view, stack, half);
    const std::optional<Content> staying = half_of(view, stack, 1 - half);
    const VP::Connection *const room = feeding(view, stack + std::string(switch_node));
    const VP::Connection *const tabs =
        connection_from(view, stack + std::string(switch_tabs_node), tabs_port);
    if (!going || !staying || !room || !tabs)
      throw std::runtime_error(std::format("{} holds no content in a half", stack));
    const VP::Connection into_room = *room; // copied: each edit replaces the view
    const VP::Connection out_tabs = *tabs;
    send(call, std::format("node remove keep {}", stack));
    connect(call, {.name = into_room.name, .from = into_room.from, .to = staying->area});
    const std::string named_tabs =
        std::format("{}-{}", content_name(*staying), tabs_port);
    connect(
        call,
        {.name = free_name(call, named_tabs), .from = staying->tabs, .to = out_tabs.to});
    return *going;
  }

  // The half a stack shows: while its switch follows the keys, the one whose room reaches
  // the node with them, as the switch finds it; else the one its param names.
  std::size_t shown_of(const VP::View &view, const std::string &stack) const {
    const std::string switcher = stack + std::string(switch_node);
    if (_typed && !_typed->focus.empty() && connected(view, switcher, typed_port))
      for (std::size_t half = 0; half < half_ports.size(); ++half)
        if (const VP::Connection *const room =
                connection_from(view, switcher, half_ports[half]))
          for (const VP::Endpoint &to : room->to)
            if (reaches(view, {to.node}, _typed->focus))
              return half;
    return shown_in(view, stack);
  }

  // The pointer takes the panel holding the node, as a press on its strip would, while
  // the press that sent the line still holds, and a drop moves the node, so a project
  // tab dragged off the menubar moves its desk: asked of the node following the pointer,
  // in its seats. Refused for a node no panel it seats holds; nothing for a press let go
  // already, as in the frame that sent it.
  void grab(VP::Call &call, const std::string &node) override {
    const VP::View &view = *call.view(_view);
    const std::optional<Holder> holder = holding(view, node);
    const auto seated = holder ? std::ranges::find(_seated, holder->panel, &Seated::panel)
                               : _seated.end();
    if (seated == _seated.end())
      throw std::runtime_error(
          std::format("{} is in no panel {} seats; ls lists the nodes", node, _name));
    if (!_pressing)
      return;
    _given = {.panel = seated->panel,
              .node = node,
              .splits = splits(view, *call.view(""), seated->panel),
              .count = _given.count + 1,
              .after = _cooks};
    _seats->grab = _given;
  }

  // The share of its room a dock's first half takes as a panel moves beside a target: as
  // the line's last word gives the one moved, else as ratio_beside has it.
  float ratio_for(const VP::View &view, std::string_view target, std::string_view side) {
    if (!_share)
      return ratio_beside(view, target, side);
    return side == "left" || side == "top" ? *_share : 1.0f - *_share;
  }

  // The lines that put what the panels beside a panel hold where it is now, from that
  // panel holding it all, as the desks sit in theirs at a start: top-down, a dock's half
  // not holding the one the panel keeps gets its first moved beside that one, with the
  // half's share, then each half is laid out in its place, a panel's others joining its
  // first. They name only what panels hold, as desks, never a panel or a dock, whose
  // names a next start chooses anew, so hosted.log can keep them. A node a panel holds
  // stands for that panel and is the one kept, as the start's desk once its seat went.
  void lines(VP::Call &call, const std::string &named) override {
    const VP::View &view = *call.view(_view);
    const std::optional<Holder> holder = holding(view, named);
    const std::string panel = holder ? holder->panel : named;
    const VP::Node *const own = node_in(view, panel);
    const VP::Endpoint start{panel + std::string(bar_node), std::string(area_port)};
    const VP::Connection *const root = room_of(view);
    if (!own || own->recipe != panel_recipe || !feeding(view, start.node) || !root)
      throw std::runtime_error(
          std::format("{} is no panel {} seats, nor a node one holds; ls lists the nodes",
                      named,
                      _name));
    std::vector<std::string> kept;
    if (holder)
      kept.push_back(named);
    else
      held_under(view, start, kept);
    std::vector<std::string> lines;
    for (const VP::Endpoint &top : root->to) {
      std::vector<std::string> held;
      held_under(view, top, held);
      if (held.empty())
        continue;
      lay_out(view, top, kept.empty() ? held.front() : kept.front(), true, lines);
      break;
    }
    if (lines.empty())
      return call.reply(std::format(
          "{} holds all that the panels {} seats hold: no line moves any", panel, _name));
    std::string text;
    for (const std::string &line : lines)
      text.append(text.empty() ? "" : "\n").append(line);
    call.reply(text);
  }

  // Lays out what a dock's split or a panel's bar seats in its place, which the panel
  // holding the anchor has: all that is not moved yet with it while gathered, as at the
  // start, else it alone.
  void lay_out(const VP::View &view,
               const VP::Endpoint &end,
               const std::string &anchor,
               bool gathered,
               std::vector<std::string> &lines) const {
    if (end.node.ends_with(bar_node)) {
      std::vector<std::string> held;
      held_under(view, end, held);
      if (!gathered)
        for (const std::string &node : held)
          if (node != anchor)
            lines.push_back(std::format("{}{} {} middle", placing, node, anchor));
      return;
    }
    // The dock's own node holds its split's params, as a save writes the view.
    const VP::Node *const dock =
        end.node.ends_with(split_node) && end.port == area_port
            ? node_in(view,
                      std::string_view(end.node).substr(
                          0, end.node.size() - split_node.size()))
            : nullptr;
    if (!dock)
      return;
    std::array<std::vector<VP::Endpoint>, 2> ends;
    std::array<std::vector<std::string>, 2> held;
    for (std::size_t half = 0; half < half_ports.size(); ++half)
      for (const VP::Connection &connection : view.connections)
        if (connection.from.node == end.node && connection.from.port == half_ports[half])
          for (const VP::Endpoint &to : connection.to) {
            ends[half].push_back(to);
            held_under(view, to, held[half]);
          }
    if (held[0].empty() || held[1].empty()) {
      for (const VP::Endpoint &each : ends[held[0].empty() ? 1 : 0])
        lay_out(view, each, anchor, gathered, lines);
      return;
    }
    const bool first = std::ranges::find(held[0], anchor) != held[0].end();
    const std::string &other = held[first ? 1 : 0].front();
    const bool across = param_value(*dock, "split.axis") != "y";
    const std::string_view written = param_value(*dock, "split.ratio");
    float ratio = written.empty() ? even : number<float>(written);
    // A half hidden or maximized gives a share of 0 or 1, which no move takes: the line
    // gives the share a show gives back.
    if (!(ratio > 0.0f && ratio < 1.0f))
      ratio = kept_ratio(view, end.node);
    // In a whole the ratio is of it; a move's share is of the place the dock has.
    if (const auto [low, high] = shown_place(view, end.node, across ? 0 : 1);
        connected(view, end.node, whole_port) && high > low)
      ratio = std::clamp(
          (ratio - low) / (high - low), 1.0f / ratio_steps, 1.0f - 1.0f / ratio_steps);
    lines.push_back(
        std::format("{}{} {} {} {}",
                    placing,
                    other,
                    anchor,
                    across ? (first ? "right" : "left") : (first ? "bottom" : "top"),
                    first ? 1.0f - ratio : ratio));
    for (const VP::Endpoint &each : ends[0])
      lay_out(view, each, first ? anchor : other, first && gathered, lines);
    for (const VP::Endpoint &each : ends[1])
      lay_out(view, each, first ? other : anchor, !first && gathered, lines);
  }

  // What the panels under a dock's split or a panel's bar hold, as seat finds them, in
  // the order they show: a dock's first half's, then its second's.
  static void held_under(const VP::View &view,
                         const VP::Endpoint &end,
                         std::vector<std::string> &held) {
    if (end.port != area_port)
      return;
    if (end.node.ends_with(split_node)) {
      for (const std::string_view half : half_ports)
        for (const VP::Connection &connection : view.connections)
          if (connection.from.node == end.node && connection.from.port == half)
            for (const VP::Endpoint &to : connection.to)
              held_under(view, to, held);
    } else if (end.node.ends_with(bar_node)) {
      const std::string_view panel =
          std::string_view(end.node).substr(0, end.node.size() - bar_node.size());
      if (const std::optional<Content> content = content_of(view, panel))
        held_in(view, *content, held);
    }
  }

  // What a content is, by name: each half's of a stack, else the innermost node holding
  // every port its room goes to, as ide.desks.ray-cubes for a desk's two.
  static void
  held_in(const VP::View &view, const Content &content, std::vector<std::string> &held) {
    if (const std::string stack = stack_of(view, content); !stack.empty()) {
      for (std::size_t half = 0; half < half_ports.size(); ++half)
        if (const std::optional<Content> each = half_of(view, stack, half))
          held_in(view, *each, held);
      return;
    }
    std::string_view node = content.area.front().node;
    for (const VP::Endpoint &to : content.area)
      while (!node.empty() && !VP::within(to.node, node))
        node = parent_of(node);
    if (!node.empty())
      held.emplace_back(node);
  }

  // A content a stack holds in a half, as a desk, goes: the stack lets go of it, the
  // other half taking its place, and it joins what the target's middle holds, or at an
  // edge goes beside the target, in a panel of its own.
  void move_held(VP::Call &call,
                 const Holder &holder,
                 const std::string &target,
                 std::string_view side) {
    check_target(call, holder.panel, target, side);
    const auto &[stack, half] = holder.halves.front();
    const Content going = let_go(call, stack, half);
    if (side != middle)
      seat_new(call, going, holder.panel, target, side);
    else if (holds_nothing(*call.view(_view), target))
      fill(call, going, target);
    else
      join(call, going, target);
    order_docks(call);
  }

  // A stack in the target's place holds what it held and the content, which shows.
  void join(VP::Call &call, const Content &content, const std::string &target) {
    const VP::View &view = *call.view(_view);
    const Content held = *content_of(view, target);
    const VP::Connection room =
        *connection_from(view, target + std::string(bar_node), rest_port);
    const VP::Connection tabs =
        *connection_into(view, target + std::string(tabs_node), items_port);
    const std::string stack =
        free_node(view, std::format("{}.{}", parent_of(target), stack_recipe));
    const std::string switcher = stack + std::string(switch_node);
    const std::string tabs_of = stack + std::string(switch_tabs_node);
    const std::string parent(parent_of(target));
    // A content under a find bar goes with it, as a graph copied.
    const bool finding = finder_of(view, content.tabs.node) ==
                         std::format("{}.{}", parent, content_name(content));
    send(call,
         std::format("node add {} recipe={} param={}={}",
                     stack,
                     stack_recipe,
                     shown_switch,
                     half_ports[1]));
    // With no strip to press a tab on, the keys say which half shows. Read anew: each
    // edit replaces the view.
    const VP::View &added = *call.view(_view);
    if (const VP::Connection *const keys = connection_into(added, _name, typed_port);
        keys && stripless(added, target))
      connect(call,
              {.name = keys->name,
               .from = keys->from,
               .to = {{switcher, std::string(typed_port)}}});
    // Listed before the target, the content joining it too, so the panel's strip draws
    // over both, and before what draws over the panels.
    send(call, std::format("node move {} {}", stack, target));
    // A content of another node's, as a desk the desks node holds, stays listed there.
    if (const std::string moved = std::format("{}.{}", parent, content_name(content));
        node_in(*call.view(_view), moved))
      send(call, std::format("node move {} {}", moved, target));
    if (finding)
      send(call, std::format("node move {}.{} {}", parent, tabs_name(content), target));
    send(call, std::format("disconnect {}", room.name));
    send(call, std::format("disconnect {}", tabs.name));
    connect(call,
            {.name = room.name,
             .from = room.from,
             .to = {{switcher, std::string(area_port)}}});
    const std::array contents{held, content};
    for (std::size_t half = 0; half < contents.size(); ++half) {
      const std::string_view name = content_name(contents[half]);
      // The first half's room goes to the tabs too, by which they find the switch.
      VP::Connection room_of{.name = free_name(call, std::format("{}-area", name)),
                             .from = {switcher, std::string(half_ports[half])},
                             .to = contents[half].area};
      if (half == 0)
        room_of.to.push_back({tabs_of, std::string(half_ports[0])});
      connect(call, room_of);
      connect(call,
              {.name = free_name(call, std::format("{}-{}", name, tabs_port)),
               .from = contents[half].tabs,
               .to = {{tabs_of, std::format("{}-{}", half_ports[half], tabs_port)}}});
    }
    connect(call,
            {.name = free_name(call, std::format("{}-{}", short_name(stack), tabs_port)),
             .from = {tabs_of, std::string(tabs_port)},
             .to = tabs.to});
  }

  // A new panel holds the content, in a new dock in the target's place (dock_in); the
  // panel takes what the one the content left takes, its theme, its font and its atlas,
  // but its room and its tabs. It is named for the kind it holds, numbered while a panel
  // has that name, as ide.output2-panel, not for the node its content is, as
  // ide.output-bar, so its button reads as the manifest's panels' do and panel focus
  // finds it by its kind.
  void seat_new(VP::Call &call,
                const Content &content,
                const std::string &source,
                const std::string &target,
                std::string_view side) {
    const VP::View &view = *call.view(_view);
    const std::string parent(parent_of(target));
    // As move reads it, since a line before the first frame comes before start.
    read_written(call.files());
    std::vector<std::string> kinds;
    kinds_in(view, content, kinds);
    const std::string panel = free_node(
        view,
        std::format(
            "{}.{}", parent, kinds.empty() ? content_name(content) : kinds.front()),
        panel_suffix);
    forget_place(panel);
    const std::string own = source + ".";
    std::vector<VP::Connection> grown;
    for (const VP::Connection &connection : view.connections) {
      VP::Connection more = connection;
      for (const VP::Endpoint &to : connection.to) {
        const bool room =
            to.node == source + std::string(bar_node) && to.port == area_port;
        if (to.node.starts_with(own) && !room && to.port != items_port)
          more.to.push_back({panel + to.node.substr(source.size()), to.port});
      }
      if (more.to.size() != connection.to.size())
        grown.push_back(std::move(more));
    }
    // From a panel with no strip, as the desks', into one with none.
    send(call,
         std::format("node add {} recipe={}{}",
                     panel,
                     panel_recipe,
                     stripless(view, source) ? " param=bar.size=0" : ""));
    send(call, std::format("node move {} {}", panel, _name));
    for (const VP::Connection &connection : grown) {
      send(call, std::format("disconnect {}", connection.name));
      connect(call, connection);
    }
    const std::string_view name = content_name(content);
    connect(call,
            {.name = free_name(call, std::format("{}-area", name)),
             .from = {panel + std::string(bar_node), std::string(rest_port)},
             .to = content.area});
    connect(call,
            {.name = free_name(call, std::format("{}-{}", name, tabs_port)),
             .from = content.tabs,
             .to = {{panel + std::string(tabs_node), std::string(items_port)},
                    {panel + std::string(hit_node), std::string(items_port)}}});
    dock_in(call, panel, target, side);
  }

  // A panel no dock seats goes beside the target, in a new dock in the target's place,
  // listed before it, so its ground draws first; the dock takes the theme the panel's
  // ground takes and the metrics its strip takes, so a drag of its seam keeps each half a
  // cell as the docking does. A share the line gives is of the target's place once every
  // panel shows, or as it is now in the room a maximize holds; with none it is as it is
  // now, as a drop's preview lights it, and only the panels under it give it the room, as
  // a move's.
  void dock_in(VP::Call &call,
               const std::string &panel,
               const std::string &target,
               std::string_view side) {
    const VP::View &view = *call.view(_view);
    const Outermost outermost = outermost_of(view);
    const std::string dock =
        free_node(view, std::format("{}.{}", parent_of(target), dock_recipe));
    std::vector<VP::Connection> grown;
    for (const VP::Connection &connection : view.connections) {
      VP::Connection more = connection;
      for (const VP::Endpoint &to : connection.to)
        if (to.node == panel + ".rects")
          more.to.push_back({dock + ".rects", to.port});
        else if (to.node == panel + std::string(bar_node) && to.port == font_port)
          more.to.push_back({dock + std::string(split_node), to.port});
      if (more.to.size() != connection.to.size())
        grown.push_back(std::move(more));
    }
    const std::string seat = seat_of(view, target);
    const glm::length_t along = side == "left" || side == "right" ? 0 : 1;
    still_maximized(view);
    const bool held = held_room(view, seat);
    const VP::Connection seats = *feeding(view, seat);
    // The new dock counts in the whole the dock it goes into counts in, the outermost
    // for a target it seats, as a desk's docks do.
    const std::optional<Seating> above = seating_of(view, seat);
    const VP::Connection *const whole =
        connection_into(view, above ? above->split : outermost.split, whole_port);
    const float share = ratio_for(view, target, side);
    const float ratio = !whole   ? share
                        : _share ? in_shown(view, seat, along, share, held)
                                 : share_in(place_now(view, seat, along), share);
    const std::optional<VP::Connection> wholes =
        whole ? std::optional(VP::Connection{.name = whole->name, .from = whole->from})
              : std::nullopt;
    send(call,
         std::format("node add {} recipe={} param=split.axis={} param=split.ratio={:.3f}",
                     dock,
                     dock_recipe,
                     along == 0 ? "x" : "y",
                     ratio));
    send(call, std::format("node move {} {}", dock, target));
    if (wholes)
      connect(call,
              {.name = wholes->name,
               .from = wholes->from,
               .to = {{dock + std::string(split_node), std::string(whole_port)}}});
    for (const VP::Connection &connection : grown) {
      send(call, std::format("disconnect {}", connection.name));
      connect(call, connection);
    }
    send(call, std::format("disconnect {}", seats.name));
    reseat(call, seats, seat, {dock + std::string(split_node), std::string(area_port)});
    seat_halves(call, dock + std::string(split_node), panel, target, side);
    keep_outermost(call, outermost);
    hold_seated(*call.view(_view), panel, along, held);
    make_room(call, panel);
  }

  // A panel its desk's lines brought back finding its place taken, as another panel moved
  // there while it was gone, gets another: the half of a dock no panel is in, as its own
  // close left the one it was in, else beside the panel with the most room, which shares
  // it, along its longer side; false with neither (F-380).
  bool find_place(VP::Call &call, const std::string &panel) {
    const VP::View &view = *call.view(_view);
    std::vector<std::string> docks;
    std::size_t first_panel = view.nodes.size();
    if (const VP::Connection *const root = feeding(view, _name))
      for (const VP::Endpoint &to : root->to)
        if (to.node != _name)
          nest(view, to, docks, first_panel);
    for (const std::string &dock : docks)
      for (const std::string_view half : half_ports)
        if (!connection_from(view, dock + std::string(split_node), half)) {
          connect(call,
                  {.name = free_name(call, short_name(panel)),
                   .from = {dock + std::string(split_node), std::string(half)},
                   .to = {{panel + std::string(bar_node), std::string(area_port)}}});
          return true;
        }
    const auto room_of = [&](const Seated &seated) {
      const std::string bar = seated.panel + std::string(bar_node);
      return feeding(view, bar) && !hidden(view, bar)
                 ? static_cast<std::uint64_t>(seated.area.extent.x) * seated.area.extent.y
                 : std::uint64_t{0};
    };
    const auto widest = std::ranges::max_element(_seated, {}, room_of);
    if (widest == _seated.end() || room_of(*widest) == 0)
      return false;
    const glm::uvec2 extent = widest->area.extent;
    const std::string target = widest->panel; // copied: a line may seat them anew
    dock_in(call, panel, target, extent.x >= extent.y ? "right" : "bottom");
    order_docks(call);
    return true;
  }

  // Whether a node is a panel of its own that no dock seats, holding something, as one a
  // desk's lines brought back whose place was taken.
  bool unseated(const VP::View &view, std::string_view panel) const {
    const VP::Node *const node = node_in(view, panel);
    return node && owns(panel) && node->recipe == panel_recipe &&
           !feeding(view, std::string(panel) + std::string(bar_node)) &&
           content_of(view, panel);
  }

  // The view a deck shows goes into a deck of its own, in a new panel beside the target,
  // as a file an editor shows goes into another editor: the decks' holds and shown params
  // follow, and the connection bringing the view's pane its room then comes from the deck
  // holding it, so the pane, and what it holds, as a frame held still, stay. The new deck
  // takes what the deck the view left takes, but its room, as the keys part's typed, and
  // is named for the kind of the panel the view left, which it takes as its kind, so its
  // panel is of that kind too.
  void move_view(VP::Call &call,
                 const std::string &deck,
                 const std::string &panel,
                 const std::string &target,
                 std::string_view side) {
    const VP::View &view = *call.view(_view);
    const VP::View &top = *call.view("");
    const auto hosts = [&](std::string_view name) {
      return std::ranges::any_of(projects(top, _view), [&](const VP::Child &child) {
        return child.name == name;
      });
    };
    const VP::Node &node = *node_in(view, deck);
    // Copied first: each edit replaces the view these point into.
    const std::string moved = deck_shows(node, shown_by(view), hosts);
    if (moved.empty())
      throw std::runtime_error(std::format("{} shows no view to move", deck));
    std::vector<std::string> left = split_names(param_value(node, holds_param));
    std::erase(left, moved);
    const VP::Connection *const room = connection_from(view, deck, moved);
    const std::optional<VP::Connection> pane = room ? std::optional(*room) : std::nullopt;
    const std::string kind(kind_of(panel));
    const std::string into =
        free_node(view, std::format("{}.{}", parent_of(target), kind));
    std::vector<VP::Connection> grown;
    for (const VP::Connection &connection : view.connections) {
      VP::Connection more = connection;
      for (const VP::Endpoint &to : connection.to)
        if (to.node == deck && to.port != area_port)
          more.to.push_back({into, to.port});
      if (more.to.size() != connection.to.size())
        grown.push_back(std::move(more));
    }
    send(call,
         std::format("node add {} recipe={} param={}={} param={}={} param={}={}",
                     into,
                     deck_recipe,
                     holds_param,
                     moved,
                     shown_param,
                     moved,
                     kind_param,
                     kind));
    send(call, std::format("node move {} {}", into, _name));
    for (const VP::Connection &connection : grown) {
      send(call, std::format("disconnect {}", connection.name));
      connect(call, connection);
    }
    seat_new(call,
             {.area = {{into, std::string(area_port)}},
              .tabs = {into, std::string(tabs_port)}},
             panel,
             target,
             side);
    send(call,
         left.empty()
             ? std::format("param unset {} {}", deck, holds_param)
             : std::format("param set {} {} {}", deck, holds_param, joined_names(left)));
    if (pane) {
      send(call, std::format("disconnect {}", pane->name));
      connect(call, {.name = pane->name, .from = {into, moved}, .to = pane->to});
    }
  }

  // The pins a panel's content reaches that show a pin, as the output panel's behind its
  // switch; empty for none, or for pins showing none, as while a picture file shows. Only
  // pins this docking owns, as deck_in.
  std::string pinned_in(const VP::View &view, std::string_view panel) const {
    for (const VP::Node &node : view.nodes)
      if (node.recipe == pins_recipe && owns(node.name) &&
          holds(view, panel, node.name)) {
        const std::vector<std::string> held = split_names(param_value(node, holds_param));
        if (std::ranges::find(held, param_value(node, shown_param)) != held.end())
          return node.name;
      }
    return {};
  }

  // The pin a pins node shows goes into pins of their own, in a new output panel beside
  // the target, as a deck's view goes; they keep it in view as the ones it left did,
  // drawn by previews of their own. The pins it left show the next they hold, or,
  // holding none, give the switch's half back to the project, or, added by a move, go
  // with their panel.
  void move_pin(VP::Call &call,
                const std::string &pins,
                const std::string &panel,
                const std::string &target,
                std::string_view side) {
    // Copied first: each edit replaces the view these point into.
    const VP::View &view = *call.view(_view);
    const VP::Node &node = *node_in(view, pins);
    const std::string moved(param_value(node, shown_param));
    const std::string project(param_value(node, project_param));
    const std::string switcher(param_value(node, switch_param));
    std::vector<std::string> left = split_names(param_value(node, holds_param));
    std::erase(left, moved);
    const bool own = node_in(_written, pins) != nullptr;
    add_pins(call, project, moved, panel, target, side);
    if (left.empty() && !own) {
      remove_pins(call, pins);
      return;
    }
    send(call,
         left.empty()
             ? std::format("param unset {} {}", pins, holds_param)
             : std::format("param set {} {} {}", pins, holds_param, joined_names(left)));
    send(call,
         left.empty()
             ? std::format("param unset {} {}", pins, shown_param)
             : std::format("param set {} {} {}", pins, shown_param, left.front()));
    if (left.empty() && !switcher.empty())
      send(call, std::format("param set {} {} {}", switcher, shown_param, project_half));
  }

  // Pins of their own for the project, in a new panel of the kind of the one given, as an
  // output panel, beside the target, or in its middle as a tab, holding the pin given,
  // shown, or none, as graph pin then fills them; named for that kind, which they take as
  // theirs; drawn by previews of their own, added after the panel, so the picture draws
  // over its ground. Listed before the docking part, as the panel's tabs, which read
  // theirs, then draw under its marks.
  void add_pins(VP::Call &call,
                const std::string &project,
                const std::string &pin,
                const std::string &panel,
                const std::string &target,
                std::string_view side) {
    const VP::View &view = *call.view(_view);
    const std::string parent(parent_of(target));
    const std::string kind(kind_of(panel));
    const std::string into = free_node(view, std::format("{}.{}", parent, kind));
    const std::string drawn =
        free_node(view, std::format("{}.pin-{}", parent, previews_recipe));
    std::string add = std::format("node add {} recipe={} param={}={} param={}={}",
                                  into,
                                  pins_recipe,
                                  project_param,
                                  project,
                                  kind_param,
                                  kind);
    if (!pin.empty())
      add += std::format(" param={}={} param={}={}", holds_param, pin, shown_param, pin);
    send(call, add);
    send(call, std::format("node move {} {}", into, _name));
    seat_or_join(call,
                 {.area = {{into, std::string(area_port)}},
                  .tabs = {into, std::string(tabs_port)}},
                 panel,
                 target,
                 side);
    send(call, std::format("node add {} recipe={}", drawn, previews_recipe));
    send(call, std::format("node move {} {}", drawn, _name));
    connect(
        call,
        {.name = free_name(call, std::format("{}-{}", short_name(into), previews_port)),
         .from = {into, std::string(previews_port)},
         .to = {{drawn, std::string(previews_port)}}});
  }

  // A content goes from a stack, named as its tab's close mark names it: a graph or a
  // terminal by its node in the chain, while another of its desk stays, pins the docking
  // part added by their node; false for any other.
  bool remove_added(VP::Call &call, const VP::View &view, const std::string &node) {
    const auto named = [&](const auto *chain) {
      return chain && std::ranges::any_of(
                          *chain, [&](const auto *each) { return each->name() == node; });
    };
    if (named(_graphs) && spare(node)) {
      remove_graph(call, node);
      return true;
    }
    if (named(_terminals) && spare(node)) {
      remove_copy(call, node, terminals_port);
      return true;
    }
    const VP::Node *const pins = node_in(view, node);
    if (!pins || pins->recipe != pins_recipe || !_written_read || node_in(_written, node))
      return false;
    remove_pins(call, node);
    return true;
  }

  // Pins a move added go, with the panel holding them and the previews drawing them.
  void remove_pins(VP::Call &call, const std::string pins) {
    const VP::Connection *const drawing =
        connection_from(*call.view(_view), pins, previews_port);
    const std::vector<VP::Endpoint> drawers =
        drawing ? drawing->to : std::vector<VP::Endpoint>();
    remove_seated(call, pins);
    send(call, std::format("node remove keep {}", pins));
    for (const VP::Endpoint &drawer : drawers)
      send(call, std::format("node remove keep {}", drawer.node));
  }

  // The editor whose tabs a panel's content hands on; none for none.
  VP_VIEW::Editor *editor_of(const Content &content) const {
    if (!_editors)
      return nullptr;
    const auto found =
        std::ranges::find_if(*_editors, [&](const VP_VIEW::Editor *editor) {
          return editor->name() == content.tabs.node;
        });
    return found == _editors->end() ? nullptr : *found;
  }

  // The file the editor shows goes into a new editor, in a panel of its own beside the
  // target; then it closes in the editor it left, so a file is open in one editor at a
  // time. A file with changes stays, as closing it would drop them; so does one not on
  // disk, as a tab new's with no name yet, which the new editor could not read: a tab of
  // its own with no name yet opens there instead, as tab new opens one, once the new
  // editor is bound, as it is none before.
  void move_file(VP::Call &call,
                 VP_VIEW::Editor &editor,
                 const std::string &panel,
                 const std::string &target,
                 std::string_view side) {
    const std::string file(editor.shown());
    if (editor.changed())
      throw std::runtime_error(
          std::format("{} has changes: write saves them before it moves", file));
    const std::string text = add_editor(call, editor, panel, target, side);
    const std::filesystem::path path(file);
    const std::vector<std::string> beside =
        call.files().list(path.parent_path().string());
    if (std::ranges::find(beside, path.filename().string()) == beside.end()) {
      _showing = {.line = std::format("{}: tab new {}", _view, text), .binds = _binds};
      return;
    }
    send(call, std::format("param set {} file {}", text, VP::quoted(file)));
    send(call, std::format("close {}", VP::quoted(file)));
  }

  // A text-area like the editor's, in a panel of its own beside the target. Returns its
  // text node.
  std::string add_editor(VP::Call &call,
                         const VP_VIEW::Editor &editor,
                         const std::string &panel,
                         const std::string &target,
                         std::string_view side) {
    const Copy text =
        add_copy(call, editor.name(), editors_port, _editors->back()->name(), false);
    seat_new(call, text.content, panel, target, side);
    return text.node;
  }

  // A copy of a chained content: its node in the chain, and what a panel holds of it.
  struct Copy {
    std::string node;
    Content content;
  };

  // A content of a chained kind, an editor, a graph or a terminal, copied by its node in
  // the chain, with its find bar, whose host is then the copy: each takes what the one
  // copied takes but its room, its place in the chain and a graph's place, and, given
  // params, the copied one's params but the one named without, as a graph's where it is,
  // and not a terminal's conversations, and, given none, its kind alone. The copy goes in
  // the chain just before the last, which answers the kind's commands, so that one stays
  // (Chains.h). Returns its node in the chain, as ide.graph2.graph for ide.graph.graph,
  // and what a panel holds of it: the room of its find bar, else its own, and its tabs.
  Copy add_copy(VP::Call &call,
                std::string_view chained,
                std::string_view chain_port,
                const std::string last, // copied, as split's graph is
                bool params,
                std::string_view without = {}) {
    // Copied first: each edit replaces the view these point into.
    const VP::View &view = *call.view(_view);
    const std::string content(parent_of(chained));
    const std::string fresh = numbered(view, content);
    const std::string node = fresh + std::string(chained.substr(content.size()));
    const std::string room = room_in(view, content);
    const std::string finder = finder_of(view, chained);
    const std::string finder_fresh =
        finder.empty() ? std::string() : numbered(view, finder);
    const std::string finder_room =
        finder.empty() ? std::string() : room_in(view, finder);
    std::vector<VP::Param> finding =
        finder.empty() ? std::vector<VP::Param>() : node_in(view, finder)->params;
    for (VP::Param &param : finding)
      if (param.key == host_param)
        param.value = node;
    // A copy given no params still takes its kind, so the rules for its chain hold for
    // its panel too, as an editor's unsaved files keep it.
    const std::string kind_key =
        std::format("{}.{}", chained.substr(content.size() + 1), kind_param);
    std::vector<VP::Param> given = node_in(view, content)->params;
    std::erase_if(given, [&](const VP::Param &param) {
      return param.key == without || (!params && param.key != kind_key);
    });
    // The find bar first, as the manifest lists its own before what it finds in.
    if (!finder.empty())
      add_like(call, finder, finder_fresh, finding);
    add_like(call, content, fresh, given);
    Copy copy{.node = node,
              .content = {
                  .area = {{fresh + room.substr(content.size()), std::string(area_port)}},
                  .tabs = {node, std::string(tabs_port)}}};
    if (!finder.empty()) {
      const std::string found = finder_fresh + finder_room.substr(finder.size());
      connect(call,
              {.name = free_name(
                   call, std::format("{}-{}", short_name(finder_fresh), rest_port)),
               .from = {found, std::string(rest_port)},
               .to = copy.content.area});
      copy.content.area = {{found, std::string(area_port)}};
    }
    for (const std::string &line : chain_splicing(
             *call.view(_view),
             node,
             chain_port,
             last,
             free_name(call, std::format("{}-{}", short_name(fresh), chain_port))))
      send(call, line);
    return copy;
  }

  // A node named fresh like the one given, with the params given, listed before the
  // docking part as a panel is: it takes what that one takes, through each connection
  // reaching a node inside it, but its room, its place in a chain and a graph's place.
  void add_like(VP::Call &call,
                const std::string &like,
                const std::string &fresh,
                std::span<const VP::Param> params) {
    const VP::View &view = *call.view(_view);
    const std::string own = like + ".";
    std::vector<VP::Connection> grown;
    for (const VP::Connection &connection : view.connections) {
      VP::Connection more = connection;
      for (const VP::Endpoint &to : connection.to)
        if (to.node.starts_with(own) && to.port != area_port && to.port != before_port &&
            to.port != place_port)
          more.to.push_back({fresh + to.node.substr(like.size()), to.port});
      if (more.to.size() != connection.to.size())
        grown.push_back(std::move(more));
    }
    // A value holding a blank, as the folder a graph shows may, is no part of a word of
    // node add, so a line of its own sets it, as the desks keep one (F-378).
    std::string add =
        std::format("node add {} recipe={}", fresh, node_in(view, like)->recipe);
    std::vector<std::string> sets;
    for (const VP::Param &param : params)
      if (param.value.find_first_of(VP::blanks) == std::string::npos)
        add += std::format(" param={}={}", param.key, param.value);
      else
        sets.push_back(set_line(fresh, param.key, VP::quoted(param.value)));
    send(call, add);
    for (const std::string &line : sets)
      send(call, line);
    send(call, std::format("node move {} {}", fresh, _name));
    for (const VP::Connection &connection : grown) {
      send(call, std::format("disconnect {}", connection.name));
      connect(call, connection);
    }
  }

  // The line setting a param of a node, which a param of one inside its recipe names by
  // that one, as relations.folder is folder of the node's relations.
  static std::string
  set_line(std::string_view node, std::string_view key, std::string_view value) {
    const std::size_t dot = key.rfind('.');
    return dot == std::string_view::npos
               ? std::format("param set {} {} {}", node, key, value)
               : std::format("param set {}.{} {} {}",
                             node,
                             key.substr(0, dot),
                             key.substr(dot + 1),
                             value);
  }

  // A node name free for a copy, numbered as the one copied but for its own number, as
  // ide.graph3 of ide.graph2.
  static std::string numbered(const VP::View &view, std::string_view like) {
    return free_node(view, like.substr(0, like.find_last_not_of("0123456789") + 1));
  }

  // The find bar finding in a node, whose host param names it; empty for none.
  static std::string finder_of(const VP::View &view, std::string_view host) {
    for (const VP::Node &node : view.nodes)
      if (param_value(node, host_param) == host)
        return node.name;
    return {};
  }

  // A graph splits beside itself into a copy showing what it shows from where it is, in
  // a panel of its own at the side given, or in the middle as a tab of its own panel. It
  // brings no terminal, so the desk keeps one terminal tab.
  void split(VP::Call &call,
             const std::string graph, // copied: an edit may rebind the node naming it
             const std::string &panel,
             std::string_view side) {
    if (std::ranges::count_if(*_graphs, [&](const VP_VIEW::Graph *seated) {
          return owns(seated->name());
        }) >= static_cast<std::ptrdiff_t>(most_graphs))
      throw std::runtime_error(
          std::format("{} seats {} graphs at most; panel close takes an added one away",
                      nested() ? "a desk" : "a view",
                      most_graphs));
    const Copy copy = add_copy(call, graph, graphs_port, _graphs->back()->name(), true);
    seat_or_join(call, copy.content, panel, panel, side);
  }

  // The node inside a content its room goes to, as a graph-editor's bar; none for none.
  static std::string room_in(const VP::View &view, std::string_view content) {
    const std::string own = std::string(content) + ".";
    for (const VP::Connection &connection : view.connections)
      for (const VP::Endpoint &to : connection.to)
        if (to.node.starts_with(own) && to.port == area_port)
          return to.node;
    return {};
  }

  // A copy the docking part added goes, by its node in the chain: the panel holding it
  // alone goes too, the dock seating that panel giving its other half its place, or from
  // a stack the stack goes, leaving its panel the content beside it; and the chain closes
  // over it, the one before it handing on what it handed on, all of it while that one is
  // its own, only the next one's before while it is another desk's (Chains.h).
  void
  remove_copy(VP::Call &call, std::string_view chained, std::string_view chain_port) {
    const VP::View &view = *call.view(_view);
    const std::string content(parent_of(chained));
    // Copied first: each edit replaces the view these point into.
    const std::string finder = finder_of(view, chained);
    const std::array<std::string, 2> going{content, finder};
    const std::vector<std::string> closing =
        chain_closing(view,
                      chain_to(view, chain_head(view, std::string(chained), chain_port)),
                      chain_port,
                      going,
                      [&](std::string_view member) { return owns(member); });
    if (chain_port == terminals_port)
      drop_drafts(call, chained);
    remove_seated(call, room_in(view, finder.empty() ? content : finder));
    if (!finder.empty())
      send(call, std::format("node remove keep {}", finder));
    send(call, std::format("node remove keep {}", content));
    for (const std::string &line : closing)
      send(call, line);
  }

  // The words typed in each conversation's tab a terminal folding into another held,
  // moved to the file the one taking the tab keeps them in, which reads it as the tab
  // comes, so they go where the tab goes; where that one keeps some already, its own
  // stay.
  static void hand_drafts(VP::Call &call,
                          const VP_VIEW::Terminal &from,
                          const VP_VIEW::Terminal &to,
                          std::span<const std::string> chats) {
    if (from.drafts().empty() || to.drafts().empty())
      return;
    const std::vector<std::string> kept = call.files().list(from.drafts().string());
    const std::vector<std::string> there = call.files().list(to.drafts().string());
    const auto listed = [](std::span<const std::string> names,
                           const std::filesystem::path &file) {
      return std::ranges::find(names, file.filename().string()) != names.end();
    };
    for (const std::string &each : chats)
      if (const std::size_t chat = number<std::size_t>(each); chat > 0) {
        const std::filesystem::path going = from.draft(chat);
        const std::filesystem::path coming = to.draft(chat);
        if (listed(kept, going) && !listed(there, coming))
          call.files().rename(going.string(), coming.string());
      }
  }

  // The words a terminal going kept typed in its tabs go first, so a terminal later given
  // its name, as a split's next terminal2, never reads them back as its own (A03); one
  // that cannot go refuses the line, before anything else went. Undo brings the terminal
  // back without them, as it keeps nothing in .vulpen/.
  void drop_drafts(VP::Call &call, std::string_view terminal) const {
    if (!_terminals)
      return;
    for (const VP_VIEW::Terminal *const each : *_terminals)
      if (const std::filesystem::path &folder = each->drafts();
          each->name() == terminal && !folder.empty())
        for (const std::string &name : call.files().list(folder.string()))
          if (!name.ends_with('/'))
            call.files().remove((folder / name).string());
  }

  // A graph goes, and a graph of its desk that stays hands on what it handed on but its
  // chain and tabs, as its place to the terminals' prompts and where it is to the menus:
  // the last of them as the view chains them, which names one added this frame too.
  void remove_graph(VP::Call &call, const std::string graph) {
    std::string staying;
    for (const std::string &each :
         chain_to(*call.view(_view), chain_head(*call.view(_view), graph, graphs_port)))
      if (each != graph && owns(each))
        staying = each;
    std::vector<VP::Connection> handed;
    for (const VP::Connection &each : call.view(_view)->connections)
      if (!staying.empty() && each.from.node == graph && each.from.port != graphs_port &&
          each.from.port != tabs_port) {
        VP::Connection on{.name = each.name, .from = {staying, each.from.port}};
        std::ranges::copy_if(each.to, std::back_inserter(on.to), [&](const auto &to) {
          return !VP::within(to.node, parent_of(graph));
        });
        if (!on.to.empty())
          handed.push_back(std::move(on));
      }
    remove_copy(call, graph, graphs_port);
    for (VP::Connection &each : handed) {
      if (const VP::Connection *const had =
              connection_from(*call.view(_view), each.from.node, each.from.port)) {
        each.to.insert(each.to.begin(), had->to.begin(), had->to.end());
        send(call, std::format("disconnect {}", had->name));
      }
      const std::string nest = std::format("{}.", short_name(_parent));
      each.name = free_name(call,
                            nested() && each.name.starts_with(nest)
                                ? std::string_view(each.name).substr(nest.size())
                                : std::string_view(each.name));
      connect(call, each);
    }
  }

  // The conversation's tab a terminal shows goes to a panel of its own beside the target,
  // a terminal holding conversations' tabs alone, which shows it, as a press on its tab
  // there would. The terminal it left lets the tab go, so a conversation has one tab,
  // and the keys go with it where it had them. Each terminal is named in its chats param
  // by a line, as the terminals move a tab when a conversation goes on in another desk.
  void move_chat(VP::Call &call,
                 const VP_VIEW::Terminal &terminal,
                 const std::string &panel,
                 const std::string &target,
                 std::string_view side) {
    // Copied first: each edit replaces the view, and binds the terminals anew.
    const std::size_t chat = terminal.shown();
    const std::string leaving = terminal.name();
    const std::string showing = terminal.chat_line(chat);
    std::vector<std::string> rest = chats_held(*call.view(_view), terminal);
    std::erase(rest, std::to_string(chat));
    const bool typed_here = _typed && _typed->focus == leaving;
    const std::string took = add_terminal(call, terminal, panel, target, side);
    send(call, std::format("param set {} {} {}", took, on_param, chats_alone));
    send(call, chats_line(leaving, rest));
    send(call, chats_line(took, {std::to_string(chat)}));
    // As a press on the tab sends it, to the view current, whose conversation it is, once
    // the terminals bound anew hold their tabs as these lines left them: sent now, it
    // would reach the one the tab left, which still held it.
    _showing = {.line = showing, .binds = _binds};
    if (typed_here)
      send(call, std::format("focus {}", took));
  }

  // Whether a terminal holds conversations' tabs alone, as one a dragged tab went into,
  // as the lines so far left its param, whichever node holds it.
  static bool holds_chats_alone(const VP::View &view, const VP_VIEW::Terminal &terminal) {
    return held_param(view, terminal.name(), on_param) == chats_alone;
  }

  // A copy of the terminal, holding no conversation's tab, in a panel of its own beside
  // the target, its prompt showing where the graph the terminal's shows is. Returns its
  // node in the chain.
  std::string add_terminal(VP::Call &call,
                           const VP_VIEW::Terminal &terminal,
                           const std::string &panel,
                           const std::string &target,
                           std::string_view side) {
    if (std::ranges::count_if(*_terminals, [&](const VP_VIEW::Terminal *seated) {
          return owns(seated->name());
        }) >= static_cast<std::ptrdiff_t>(most_terminals))
      throw std::runtime_error(std::format(
          "{} seats {} terminals at most; panel close takes an added one away",
          nested() ? "a desk" : "a view",
          most_terminals));
    // Copied first: each edit replaces the view these point into.
    const std::string name = terminal.name();
    const VP::Connection *const place =
        connection_into(*call.view(_view), name, place_port);
    std::optional<VP::Connection> placed = place ? std::optional(*place) : std::nullopt;
    const Copy copy = add_copy(
        call, name, terminals_port, _terminals->back()->name(), true, chats_of(name));
    seat_new(call, copy.content, panel, target, side);
    if (placed) {
      send(call, std::format("disconnect {}", placed->name));
      placed->to.push_back({copy.node, std::string(place_port)});
      connect(call, *placed);
    }
    return copy.node;
  }

  // A terminal splits beside itself into one more, its own tab alone, which takes the
  // keys, as cli new asks for one. A copy of one holding conversations' tabs alone took
  // that word with its params, and shows its own tab, as it holds no other.
  void split_terminal(VP::Call &call,
                      const VP_VIEW::Terminal &terminal,
                      const std::string &panel,
                      std::string_view side) {
    const bool alone = holds_chats_alone(*call.view(_view), terminal);
    const std::string took = add_terminal(call, terminal, panel, panel, side);
    if (alone)
      send(call, std::format("param set {} {} {}", took, on_param, on_window));
    send(call, std::format("focus {}", took));
  }

  // The param of a terminal's content naming the conversations its terminal holds a tab
  // of, as command-line.chats, which a copy leaves out, so a conversation has one tab.
  static std::string chats_of(std::string_view terminal) {
    return std::format(
        "{}.{}", terminal.substr(parent_of(terminal).size() + 1), chats_param);
  }

  // The conversations a terminal holds a tab of, as its chats param names them in the
  // view, as the lines so far left it: what the terminal holds, which no part keeps a
  // copy of, so a line reads what the lines before it in its frame set.
  static std::vector<std::string> chats_held(const VP::View &view,
                                             const VP_VIEW::Terminal &terminal) {
    return split_names(terminal.chats_in(view));
  }

  // The line naming the conversations a terminal holds a tab of, as the terminal writes
  // it; none unsets the param.
  static std::string chats_line(std::string_view terminal,
                                const std::vector<std::string> &chats) {
    return chats.empty()
               ? std::format("param unset {} {}", terminal, chats_param)
               : std::format(
                     "param set {} {} {}", terminal, chats_param, joined_names(chats));
  }

  // The terminal whose tabs a panel's content hands on; none for none.
  VP_VIEW::Terminal *terminal_in(const Content &content) const {
    if (!_terminals)
      return nullptr;
    const auto found =
        std::ranges::find_if(*_terminals, [&](const VP_VIEW::Terminal *terminal) {
          return terminal->name() == content.tabs.node;
        });
    return found == _terminals->end() ? nullptr : *found;
  }

  // Whether it sits in a node inside the view's top node, as a desk's docking does in
  // ide.desks.cli, so its panels are that node's, which lines add.
  bool nested() const {
    return _parent.find('.') != std::string::npos;
  }

  // The node a content's room goes to first, as graph-find over graph, inside the node
  // the docking sits in.
  std::string_view content_name(const Content &content) const {
    return top_of(_parent, content.area.front().node);
  }

  // The node a content's tabs come from, which names what it holds, as graph under the
  // find bar its room goes to first.
  std::string_view tabs_name(const Content &content) const {
    return top_of(_parent, content.tabs.node);
  }

  // Whether the docking part added the content a node is in, as the manifest writes no
  // such node.
  bool added(std::string_view node) const {
    return _written_read && !node_in(_written, parent_of(node));
  }

  // Its copies param names what its node holds beyond its own, as the line that ran left
  // it: a rebuild of this part, which forgets what it added, reads there that they are
  // copies still, so a terminal dropped on another hands it its tabs and goes rather than
  // joining it in a stack. In the line's own step, so an undo takes both back. Not while
  // a kind its desk adds back is on its way, as those nodes are its own once it binds.
  void name_added(VP::Call &call) override {
    if (!nested() || !_written_read || _gaining > 0)
      return;
    const VP::View &view = *call.view(_view);
    const std::string own = _parent + ".";
    std::vector<std::string> copies;
    for (const VP::Node &node : view.nodes)
      if (node.name.starts_with(own) && parent_of(node.name) == _parent &&
          !node_in(_written, node.name))
        copies.push_back(node.name.substr(own.size()));
    const std::string named = joined_names(copies);
    if (named == held_param(view, _name, copies_param))
      return;
    send(call,
         copies.empty() ? std::format("param unset {} {}", _name, copies_param)
                        : std::format("param set {} {} {}", _name, copies_param, named));
  }

  // Whether another graph or terminal of its desk stays as this one goes, so its x takes
  // it rather than hiding its panel: each is a tab like the others, the one its desk's
  // lines added too, and the last hides.
  bool spare(std::string_view node) const {
    const auto others = [&](const auto *chain) {
      return chain &&
             std::ranges::any_of(
                 *chain, [&](const auto *each) { return each->name() == node; }) &&
             std::ranges::count_if(
                 *chain, [&](const auto *each) { return owns(each->name()); }) > 1;
    };
    return owns(node) && (others(_graphs) || others(_terminals));
  }

  // So too by the view alone, for a node whose port hands a chain on: whether another
  // member of that chain is its desk's too.
  bool spare(const VP::View &view, std::string_view node, std::string_view port) const {
    if (!owns(node) || !connection_from(view, node, port))
      return false;
    const std::vector<std::string> members =
        chain_to(view, chain_head(view, std::string(node), port));
    return std::ranges::count_if(members,
                                 [&](const std::string &each) { return owns(each); }) > 1;
  }

  // The graph whose tabs a panel's content hands on; none for none.
  const VP_VIEW::Graph *graph_of(const Content &content) const {
    if (!_graphs)
      return nullptr;
    const auto found = std::ranges::find_if(*_graphs, [&](const VP_VIEW::Graph *graph) {
      return graph->name() == content.tabs.node;
    });
    return found == _graphs->end() ? nullptr : *found;
  }

  // The terminal a graph's place reaches, or the terminal named itself, by its node;
  // empty for none.
  std::string terminal_of(std::string_view graph) const {
    if (!_terminals)
      return {};
    const auto found =
        std::ranges::find_if(*_terminals, [&](const VP_VIEW::Terminal *terminal) {
          return terminal->graph() == graph || terminal->name() == graph;
        });
    return found == _terminals->end() ? std::string() : (*found)->name();
  }

  // A press into a graph brings its terminal's tab to the front, as the lines typed there
  // go to that graph; its panel stays hidden if a person hid it.
  void front_terminal(VP::Cook &frame) {
    const std::string terminal = terminal_of(_focus_seen);
    if (terminal.empty() || !owns(terminal))
      return;
    if (const std::optional<Holder> holder = holder_of(frame.view(), terminal))
      for (const std::string &line : fronts(frame.view(), *holder))
        frame.commands().send(std::format("{}: {}", _view, line));
  }

  // A deck the docking part added goes, with the panel holding it, as an editor it added
  // does.
  void remove_deck(VP::Call &call, const std::string &deck) {
    remove_seated(call, deck);
    send(call, std::format("node remove keep {}", deck));
  }

  // The panel holding alone the content whose room the node takes goes, the dock seating
  // it giving its other half its place, or from a stack the stack goes, leaving its
  // panel, or the stack it is in, as of three tabs, the content beside it (F-383).
  void remove_seated(VP::Call &call, std::string_view node) {
    const VP::View &view = *call.view(_view);
    const VP::Connection *const area = feeding(view, node);
    const std::string room = area ? area->from.node : std::string();
    const std::string port = area ? area->from.port : std::string();
    if (room.ends_with(bar_node) && port == rest_port) {
      const std::string panel = room.substr(0, room.size() - bar_node.size());
      leave(call, panel);
      send(call, std::format("node remove keep {}", panel));
    } else if (room.ends_with(switch_node)) {
      let_go(call,
             room.substr(0, room.size() - switch_node.size()),
             port == half_ports[1] ? 1 : 0);
    }
  }

  // What a connection fed, at the node given, it now feeds at the endpoint given, named
  // for what it now seats.
  void reseat(VP::Call &call,
              VP::Connection connection,
              std::string_view node,
              VP::Endpoint to) {
    std::ranges::replace_if(
        connection.to, [&](const VP::Endpoint &end) { return end.node == node; }, to);
    const std::string_view seated =
        std::string_view(to.node).substr(0, to.node.rfind('.'));
    connection.name = free_name(call, short_name(seated));
    connect(call, connection);
  }

  // The name wanted, or with a number after it while a connection has it; a nested
  // docking's named for the node it sits in too, as cli.graph-tabs inside ide.desks.cli,
  // so the connections of two nodes' dockings never meet, as two desks'.
  std::string free_name(VP::Call &call, std::string_view wanted) const {
    const VP::View &view = *call.view(_view);
    const std::string base = nested() ? std::format("{}.{}", short_name(_parent), wanted)
                                      : std::string(wanted);
    std::string name = base;
    for (std::size_t count = 2; named(view, name); ++count)
      name = std::format("{}-{}", base, count);
    return name;
  }

  void connect(VP::Call &call, const VP::Connection &connection) {
    std::string line =
        std::format("connect {} {}", connection.name, connection.from.text());
    for (const VP::Endpoint &to : connection.to)
      line += ' ' + to.text();
    send(call, line);
  }

  // Each line on its own view, whichever view the line that ran the command addressed.
  void send(VP::Call &call, std::string_view line) {
    call.commands().send(std::format("{}: {}", _view, line));
  }

  VP::Command _move;
  VP::Command _grab;
  VP::Command _lines;
  VP::Command _hide;
  VP::Command _show;
  VP::Command _focus;
  VP::Command _maximize;
  VP::Command _close;
  VP::Command _close_force;
  VP::Command _list_command;
  // Where the view's manifest is, watched, and the view it writes, as read last, and
  // whether it read.
  std::string _manifest;
  VP::File _manifest_file;
  VP::View _written;
  std::string _written_text;
  bool _written_read = false;
  VP_VIEW::Items *_buttons = nullptr;
  VP_VIEW::Items _own_buttons; // a panel each it seats, as the last hands them on
  // The buttons of each kind it seats several of, which panel list lists.
  Kinds _listed;
  // The node whose tabs each panel seated holds, by the panel, as its buttons were
  // written, so a list names a graph or a terminal by where it is.
  std::map<std::string, std::string, std::less<>> _held_by;
  // The list panel list opened, as the last of the dockings hands it out, where it
  // opened, the pointer along the menubar's bottom, and whether a press came since, which
  // shuts it the next frame, once the press on one of it ran.
  VP_VIEW::Items *_list = nullptr;
  glm::ivec2 _list_at{};
  std::string _list_kind; // the kind it lists
  // The kind whose list a press shut, and the cook it did, which its button's line, from
  // the same press, comes soon after.
  std::string _shut_kind;
  std::uint64_t _shut_at = 0;
  std::uint64_t _cooks = 0;
  bool _list_pressed = false;
  // The dockings before it, as its host connects them, and those it hands on; whether it
  // is the last, which registers the panel commands.
  const VP_VIEW::Dockings *_before = nullptr;
  VP_VIEW::Dockings *_dockings = nullptr;
  std::string _keys_were; // the docking that had the keys last, by its name
  bool _head = true;
  const VP_VIEW::Editors *_editors = nullptr; // as its host connects them; none for none
  const VP_VIEW::Graphs *_graphs = nullptr;   // so too
  const VP_VIEW::Terminals *_terminals = nullptr; // so too
  std::string _focus_seen; // the node in focus as the frame before found it
  bool _focus_known = false; // whether a focus was seen since this part bound
  const VP_VIEW::Typed *_typed = nullptr; // so too
  // How often it was bound, and the line showing a conversation's tab moved, or opening a
  // tab in an editor a split added, which waits for the bind after the move, as the bind
  // counted then; none for none.
  std::uint64_t _binds = 0;
  struct Showing {
    std::string line;
    std::uint64_t binds = 0;
  };
  std::optional<Showing> _showing;
  // The terminal panel focus or a plus gave the keys, the node in focus then, and the
  // line that goes to it once they reach it, as one showing its own tab or starting a
  // conversation in it, which goes to the terminal in focus; none for none.
  struct Fronting {
    std::string reader;
    std::string from;
    std::string line;
  };
  std::optional<Fronting> _fronting;
  // The panel framed, as the focus it was found for and the panels as seated then; none
  // found for yet after a rebuild, or since the panels were seated anew.
  std::optional<std::string> _framed_for;
  std::optional<std::size_t> _framed;
  // How many files each editor held and the one it showed, by its text node, whether
  // each deck held a view or, beside the manifest's own, a preview a file, and whether
  // pins a move added held a pin, as last seen, so one that held some and holds none
  // goes, or hides, and a file opened shows.
  struct EditorSeen {
    std::size_t count = 0;
    std::string shown;
  };
  struct DeckSeen {
    bool holding = false;
    bool preview = false;
  };
  std::map<std::string, EditorSeen, std::less<>> _editors_seen;
  std::map<std::string, DeckSeen, std::less<>> _decks_seen;
  std::map<std::string, bool, std::less<>> _pins_seen;
  std::map<std::string, bool, std::less<>> _terminals_seen; // whether it held a chat
  bool _swept = false; // the decks, since the last rebuild
  // A dock's ratio before it hid a half, by its split, so showing it gives it back; and
  // the panel maximized last, with the splits its maximize gave the panel's half all of,
  // those on its way that gave it all before, and each dock seated in its room while it
  // held, with its axis, a share of that room until the maximize ends. Part memory, as
  // the places are: an undo of the restore, a restart, a replay of a log, a live swap,
  // another panel's maximize, typed or pressed, forgets it. Those docks then stay shares
  // of the room the maximize held, so a later restore or show may leave a half a cell.
  // An undo of a move made while it held leaves it as the move left it: the docks the
  // move listed, seated or swapped, and the kept ratios a swap of the outermost moved,
  // so a restore after may skip a dock or seat a half by the other's ratio (F-366).
  std::map<std::string, float, std::less<>> _ratios;
  // The docks a half of which seats no panel, as a kind's close leaves it, each until
  // its panel, back, shows again (back_ratio). Part memory, found again as it cooks.
  std::vector<std::string> _emptied;
  struct HeldDock {
    std::string split;
    glm::length_t along = 0;
  };
  struct Maximized {
    std::string panel;
    std::vector<std::string> splits, hid;
    std::vector<HeldDock> seated;
  };
  Maximized _maximized;
  std::string _name;
  std::string _parent; // the node it sits in, inside which it names what it adds
  std::string _view;   // the one it runs in, whose docks it edits
  const VP_VIEW::Rect *_area = nullptr;
  VP_VIEW::Rect _room{}; // the last area with size, which fit fits in
  Fitting _due;          // a fit asked while no room had size, waiting for one
  VP::Asked _due_asked;  // the last line that asked for it, which its lines answer
  // Where each hidden panel lay once every panel showed, in the order they hid.
  std::vector<OldPlace> _old_places;
  const VP_VIEW::Metrics *_font = nullptr;
  std::vector<Seated> _seated; // as the docks lay them out now
  // What it hands the nodes drawing over its panels: its seats, and what the pointer
  // does over them.
  VP_VIEW::Seats *_seats = nullptr;
  std::vector<Seam> _seams;    // and the seams between them
  // The kinds of panel its kinds param lists, and those its panels param does, all of
  // them while it lists none; the kinds gained, whose panels show once seated; the binds
  // left in which nodes new inside its node are its own, as lines adding a kind back add
  // them; and the nodes inside its node as the last bind found them.
  std::vector<std::string> _kinds;
  std::vector<std::string> _panels;
  std::vector<std::string> _gained;
  std::uint32_t _gaining = 0;
  std::vector<std::string> _inside;
  // The dock its area's connection seats, which a drop near an edge goes beside; none
  // while that connection seats a panel alone.
  std::string _outermost;
  // The seam a drag moves, and its ratio as the split works it out from the pointer, held
  // until let go and kept until the rebuild that sets it.
  struct Slid : Seam {
    bool held = true;
  };
  std::optional<Slid> _slid;
  // The area and the font's cell the panels were seated for; none until a frame seats
  // them, and after a rebuild.
  struct Laid {
    glm::ivec2 offset;
    glm::uvec2 extent;
    glm::uvec2 cell;
    bool operator==(const Laid &) const = default;
  };
  std::optional<Laid> _laid_out;
  std::uint32_t _shown_size = 1; // the bar above the area: its size while it showed last
  glm::vec2 _pointer{};
  bool _pressing = false;      // the left button is down, as events said
  VP_VIEW::Grabbed _given;     // the node a line gave the pointer last
  std::optional<float> _share; // the room a line moving one beside gives it
};

} // namespace

VP_OPERATOR(Docking);
