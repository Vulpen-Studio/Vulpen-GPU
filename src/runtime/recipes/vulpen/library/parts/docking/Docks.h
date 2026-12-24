#pragma once

#include "contracts/Seats.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Halves.h"
#include "shared/Panels.h"
#include "shared/Presented.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, so what it holds stays in the unnamed namespace
// of the one file that builds the part, as the class does: what a view's nodes and
// connections say of the docks, the panels and the stacks a docking seats, each a
// function of the view, which reads none of the docking's own state.
namespace {

// "To him that overcometh will I grant to sit with me in my throne, even as I also
// overcame, and am set down with my Father in his throne." Revelation 3:21

// The inner nodes of the dock and panel components that take the Rect they lay out at
// their area (Halves.h): a dock's split, which divides it, and a panel's bar, which cuts
// the panel's tab strip off its top.
constexpr std::string_view split_node = ".split";
constexpr std::string_view bar_node = ".bar";

// The sides a panel moves to, and into a panel, which then holds both under one strip of
// their tabs; and the share of a dock's room the one moved takes, half beside a panel
// and a quarter beside a dock: as the node following the pointer shows a drop (Seats.h).
using VP_VIEW::edge_share;
using VP_VIEW::even;
using VP_VIEW::middle;
using VP_VIEW::sides;

// The ports a panel takes its content's room and tabs at, and the nodes of a stack: its
// switch, which hands one content the room, and its tabs, which joins theirs.
constexpr std::string_view rest_port = "rest";
constexpr std::string_view tabs_node = ".tabs";
constexpr std::string_view hit_node = ".hit";
constexpr std::string_view items_port = "items";
constexpr std::string_view tabs_port = "tabs";
constexpr std::string_view switch_node = ".switch";
constexpr std::string_view switch_tabs_node = ".tabs";

// The recipes a move adds: a stack for a panel holding two contents, a panel for one torn
// out of a stack, and a dock to seat it.
constexpr std::string_view stack_recipe = "stack";
constexpr std::string_view panel_recipe = "panel";
constexpr std::string_view dock_recipe = "dock";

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

// The node a node is inside, as ide of ide.editor-panel; a node at the top is its own,
// so a walk up by it ends by hand (F-410).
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

} // namespace
