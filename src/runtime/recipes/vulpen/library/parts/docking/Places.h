#pragma once

#include "contracts/Rect.h"
#include "contracts/Terminals.h"
#include "Docks.h"
#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, so what it holds stays in the unnamed namespace
// of the one file that builds the part, as the class does: where a panel, its strip and
// its marks lie, and what a panel, a stack and a terminal hold, each a function of the
// view or of the values given it, which the docking's class held while they named none
// of its state.
namespace {

// "He is not here: for he is risen, as he said. Come, see the place where the Lord lay."
// Matthew 28:6

// The least share of the desk a panel seated beside another leaves of one it covers in
// part: one it would leave less moves past it whole, so none is left a sliver.
constexpr float least_left = 1.0f / 16;
// A stack's param, the half its switch shows, as the switch's shown param sets it.
constexpr std::string_view shown_switch = "switch.shown";
// An editor's param naming the file it shows.
constexpr std::string_view file_param = "file";
// The command-line's param saying where it is, and its word for a terminal a dragged
// tab went into, which holds conversations' tabs alone, so a tab is never in two places.
constexpr std::string_view on_param = "on";
constexpr std::string_view chats_alone = "chats";
constexpr std::string_view on_window = "window";
// A find bar's param naming the node it finds in, as the find-bar component's
// command-line takes it, by which a copy takes a find bar of its own.
constexpr std::string_view host_param = "command-line.host";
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
// The param naming the conversations a terminal holds a tab of.
constexpr std::string_view chats_param = "chats";

// Whether a node is all its panel holds, in no stack beside another content.
bool alone(const VP::View &view, std::string_view node) {
  const std::optional<Holder> holder = holder_of(view, node);
  return holder && holder->halves.empty();
}

// Whether a node in the other half of the switch handing a content its room holds a
// file there, as an image file's preview names its switch and its file.
bool previews(const VP::View &view, std::string_view content) {
  const VP::Connection *const room = feeding(view, content);
  return room && std::ranges::any_of(view.nodes, [&](const VP::Node &node) {
           return param_value(node, switch_param) == room->from.node &&
                  !param_value(node, file_param).empty();
         });
}

// How long a bar's strip of so many rows is, as the bar lays it out.
std::int32_t strip_length(std::uint32_t rows, glm::uvec2 cell) {
  return static_cast<std::int32_t>(bar_length(rows, cell.y, ~0u));
}

// Where a panel's close mark is: the cells at the end of its strip; none while the
// strip has no room.
VP_VIEW::Rect close_of(const VP_VIEW::Rect &strip, glm::uvec2 cell) {
  const std::uint32_t wide = close_cells * cell.x;
  if (strip.extent.y == 0 || strip.extent.x < wide)
    return {};
  return {.offset = strip.offset +
                    glm::ivec2(static_cast<std::int32_t>(strip.extent.x - wide), 0),
          .extent = {wide, strip.extent.y}};
}

// The plus of a panel taking a new tab of its kind, in the cells before its close
// mark's; none for one taking none, or with no room for both.
VP_VIEW::Rect plus_of(const VP_VIEW::Rect &strip, glm::uvec2 cell, bool adds) {
  VP_VIEW::Rect plus = close_of(strip, cell);
  if (!adds || strip.extent.x < 2 * plus.extent.x)
    return {};
  plus.offset.x -= static_cast<std::int32_t>(plus.extent.x);
  return plus;
}

// What a bar leaves of an area as its rest, as the bar part lays it out (RV09): past
// its strip, size text cells along its edge's axis, a size under 1 that share of a
// one-cell bar, and past a seam's width where it parts the two; by its params, or the
// bar recipe's own where it sets none. A size that is no count, which the bar itself
// refuses, is none here, since a cast of it is undefined.
VP_VIEW::Rect rest_of(const VP::Node &bar, VP_VIEW::Rect area, glm::uvec2 cell) {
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

// Whether a split's half seats a panel: reaches a bar, or a split whose half does.
bool seats(const VP::View &view,
           std::string_view split,
           std::string_view half,
           std::size_t depth = 0) {
  for (const VP::Connection &connection : view.connections)
    if (connection.from.node == split && connection.from.port == half)
      for (const VP::Endpoint &to : connection.to)
        if (to.port == area_port && (!to.node.ends_with(split_node) ||
                                     (depth < view.connections.size() &&
                                      (seats(view, to.node, half_ports[0], depth + 1) ||
                                       seats(view, to.node, half_ports[1], depth + 1)))))
          return true;
  return false;
}

// Whether a Rect the nodes given hand on reaches the node: along each connection into a
// node's area, as a find bar hands its text the rest of its own and a switch hands one
// half the room.
bool reaches(const VP::View &view,
             std::vector<std::string> reached,
             std::string_view node) {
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

// Whether a panel's content holds the node, as the Rect its bar leaves reaches it.
bool holds(const VP::View &view, std::string_view panel, std::string_view node) {
  return reaches(view, {std::string(panel) + std::string(bar_node)}, node);
}

// Whether a terminal takes the line that shows its own tab.
bool begins(VP::CommandPort &commands) {
  const std::vector<VP::Usage> usages = commands.usages();
  return std::ranges::any_of(usages, [](const VP::Usage &usage) {
    return usage.usage.starts_with(own_tab_line);
  });
}

// The half a stack shows, as its switch's shown param says.
std::size_t shown_in(const VP::View &view, std::string_view stack) {
  const auto node = std::ranges::find(view.nodes, stack, &VP::Node::name);
  return node != view.nodes.end() && param_value(*node, shown_switch) == half_ports[1]
             ? 1
             : 0;
}

// Where a seat that shows lies along an axis now, as ratios of the whole, a dock that
// gives it all bounding nothing: the place a drop's preview lights a share of.
std::pair<float, float>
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

// A share of a place, as a ratio of the whole, in the steps param set keeps.
float share_in(std::pair<float, float> place, float share) {
  const auto [low, high] = place;
  const float step = 1.0f / ratio_steps;
  return std::clamp(std::round((low + share * (high - low)) * ratio_steps) / ratio_steps,
                    step,
                    1.0f - step);
}

// The panels hid names that a line gave room again, as the lines so far left the view.
std::vector<std::string> revealed_in(const VP::View &view,
                                     std::span<const std::string> hid) {
  std::vector<std::string> revealed;
  for (const std::string &panel : hid)
    if (seating_of(view, panel + std::string(bar_node)) &&
        !hidden(view, panel + std::string(bar_node)))
      revealed.push_back(panel);
  return revealed;
}

// How far past the edge of a panel's place a seam may lie and move with those under it:
// least_left, or, where a panel moved past the edge would keep under half its size, as
// far as the next seam that leaves it more, so a small panel beside it moves on too
// and one farther out, with more to give, gives the room (F-366).
float moved_past(const VP::View &view,
                 std::string_view bar,
                 std::pair<glm::length_t, std::size_t> along_side,
                 float edge,
                 const Spots &before) {
  const auto [along, side] = along_side;
  const std::vector<std::string> bounds = bounds_of(view, bar, along, side, cut_written);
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

// What brings a node a panel holds to the front: each stack it is in showing the half
// holding it; read before a line changes the view. A stack the view does not hold, as
// one only the insides of a component would, stays as it is.
std::vector<std::string> fronts(const VP::View &view, const Holder &holder) {
  std::vector<std::string> lines;
  for (const auto &[stack, half] : holder.halves)
    if (const auto node = std::ranges::find(view.nodes, stack, &VP::Node::name);
        node != view.nodes.end() && param_value(*node, shown_switch) != half_ports[half])
      lines.push_back(std::format(
          "param set {}{} {} {}", stack, switch_node, shown_param, half_ports[half]));
  return lines;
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
                std::size_t depth = 0) {
  const std::optional<Cut> cut = cut_written(view, seat);
  if (!cut || depth > view.connections.size())
    return far;
  const bool cuts = cut->along == along && cut->ratio > 0.0f && cut->ratio < 1.0f &&
                    connected(view, seat, whole_port);
  float near = cuts ? (low ? std::min(far, cut->ratio) : std::max(far, cut->ratio)) : far;
  for (std::size_t half = 0; half < half_ports.size(); ++half) {
    // Along the axis only the half at that end is there, the one with room where the
    // other has none; across it, both are.
    if (cut->along == along &&
        (cuts ? half != (low ? 0u : 1u) : Seating{.ratio = cut->ratio}.gives_none(half)))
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

// The content a panel shows, through each stack the half it shows; none for none.
std::optional<Content> shown_content(const VP::View &view, std::string_view panel) {
  std::optional<Content> content = content_of(view, panel);
  for (std::string stack; content && !(stack = stack_of(view, *content)).empty();)
    content = half_of(
        view,
        stack,
        param_value(*node_in(view, stack), shown_switch) == half_ports[1] ? 1 : 0);
  return content;
}

// Whether a panel's bar leaves it no strip, as the view as edited holds its size on
// the panel's own node, or on its bar's as it runs.
bool stripless(const VP::View &view, std::string_view panel) {
  const VP::Node *const own = node_in(view, panel);
  const VP::Node *const bar = node_in(view, std::string(panel) + std::string(bar_node));
  return (own && param_value(*own, "bar.size") == "0") ||
         (bar && param_value(*bar, "size") == "0");
}

// Whether a node is a panel holding nothing, as the one a docking seats desks in
// before the first comes.
bool holds_nothing(const VP::View &view, std::string_view panel) {
  const VP::Node *const node = node_in(view, panel);
  return node && node->recipe == panel_recipe && !content_of(view, panel);
}

// The docks a Rect reaches, a dock before those its halves seat, the first half's
// before the second's, and where the view lists the first panel they seat.
void nest(const VP::View &view,
          const VP::Endpoint &end,
          std::vector<std::string> &docks,
          std::size_t &first_panel) {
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

// What a content is, by name: each half's of a stack, else the innermost node holding
// every port its room goes to, as ide.desks.ray-cubes for a desk's two; none where no
// node holds them all, the walk up ending at a top node, which parent_of leaves as it
// is (F-410).
void held_in(const VP::View &view,
             const Content &content,
             std::vector<std::string> &held) {
  if (const std::string stack = stack_of(view, content); !stack.empty()) {
    for (std::size_t half = 0; half < half_ports.size(); ++half)
      if (const std::optional<Content> each = half_of(view, stack, half))
        held_in(view, *each, held);
    return;
  }
  std::string_view node = content.area.front().node;
  for (const VP::Endpoint &to : content.area)
    while (!node.empty() && !VP::within(to.node, node))
      node = node.substr(0, node.find('.') == node.npos ? 0 : node.rfind('.'));
  if (!node.empty())
    held.emplace_back(node);
}

// What the panels under a dock's split or a panel's bar hold, as seat finds them, in
// the order they show: a dock's first half's, then its second's.
void held_under(const VP::View &view,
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

// The line setting a param of a node, which a param of one inside its recipe names by
// that one, as relations.folder is folder of the node's relations.
std::string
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
std::string numbered(const VP::View &view, std::string_view like) {
  return free_node(view, like.substr(0, like.find_last_not_of("0123456789") + 1));
}

// The find bar finding in a node, whose host param names it; empty for none.
std::string finder_of(const VP::View &view, std::string_view host) {
  for (const VP::Node &node : view.nodes)
    if (param_value(node, host_param) == host)
      return node.name;
  return {};
}

// The node inside a content its room goes to, as a graph-editor's bar; none for none.
std::string room_in(const VP::View &view, std::string_view content) {
  const std::string own = std::string(content) + ".";
  for (const VP::Connection &connection : view.connections)
    for (const VP::Endpoint &to : connection.to)
      if (to.node.starts_with(own) && to.port == area_port)
        return to.node;
  return {};
}

// Whether a terminal holds conversations' tabs alone, as one a dragged tab went into,
// as the lines so far left its param, whichever node holds it.
bool holds_chats_alone(const VP::View &view, const VP_VIEW::Terminal &terminal) {
  return held_param(view, terminal.name(), on_param) == chats_alone;
}

// The param of a terminal's content naming the conversations its terminal holds a tab
// of, as command-line.chats, which a copy leaves out, so a conversation has one tab.
std::string chats_of(std::string_view terminal) {
  return std::format("{}.{}", short_name(terminal), chats_param);
}

// The conversations a terminal holds a tab of, as its chats param names them in the
// view, as the lines so far left it: what the terminal holds, which no part keeps a
// copy of, so a line reads what the lines before it in its frame set.
std::vector<std::string> chats_held(const VP::View &view,
                                    const VP_VIEW::Terminal &terminal) {
  return split_names(terminal.chats_in(view));
}

// The line naming the conversations a terminal holds a tab of, as the terminal writes
// it; none unsets the param.
std::string chats_line(std::string_view terminal, const std::vector<std::string> &chats) {
  return chats.empty()
             ? std::format("param unset {} {}", terminal, chats_param)
             : std::format(
                   "param set {} {} {}", terminal, chats_param, joined_names(chats));
}

} // namespace
