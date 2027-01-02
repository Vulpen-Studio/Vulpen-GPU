#pragma once

#include "Desk.h"
#include "Docks.h"
#include "Edit.h"
#include "Kept.h"
#include "Places.h"
#include "Room.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, as Desk.h, so what it holds stays in the unnamed
// namespace of the one file that builds the part. Where a line puts a panel and takes it
// from: beside another, in a dock of its own, or with one in a stack, and out of either,
// the dock or the stack left empty going with it.
namespace {

// "And he saith unto them, Ye shall drink indeed of my cup, and be baptized with the
// baptism that I am baptized with: but to sit on my right hand, and on my left, is not
// mine to give, but it shall be given to them for whom it is prepared of my Father."
// Matthew 20:23

// A stack in the target's place holds what it held and the content, which shows.
void join(Edit &edit, const Content &content, const std::string &target) {
  const VP::View &view = edit.view();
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
                       std::format("{}.{}", parent, edit.desk.content_name(content));
  send(edit,
       std::format("node add {} recipe={} param={}={}",
                   stack,
                   stack_recipe,
                   shown_switch,
                   half_ports[1]));
  // With no strip to press a tab on, the keys say which half shows. Read anew: each
  // edit replaces the view.
  const VP::View &added = edit.view();
  if (const VP::Connection *const keys =
          connection_into(added, edit.desk.docking, typed_port);
      keys && stripless(added, target))
    connect(edit,
            {.name = keys->name,
             .from = keys->from,
             .to = {{switcher, std::string(typed_port)}}});
  // Listed before the target, the content joining it too, so the panel's strip draws
  // over both, and before what draws over the panels.
  send(edit, std::format("node move {} {}", stack, target));
  // A content of another node's, as a desk the desks node holds, stays listed there.
  if (const std::string moved =
          std::format("{}.{}", parent, edit.desk.content_name(content));
      edit.view().node(moved))
    send(edit, std::format("node move {} {}", moved, target));
  if (finding)
    send(edit,
         std::format("node move {}.{} {}", parent, edit.desk.tabs_name(content), target));
  send(edit, std::format("disconnect {}", room.name));
  send(edit, std::format("disconnect {}", tabs.name));
  connect(
      edit,
      {.name = room.name, .from = room.from, .to = {{switcher, std::string(area_port)}}});
  const std::array contents{held, content};
  for (std::size_t half = 0; half < contents.size(); ++half) {
    const std::string_view name = edit.desk.content_name(contents[half]);
    // The first half's room goes to the tabs too, by which they find the switch.
    VP::Connection room_of{.name = free_name(edit, std::format("{}-area", name)),
                           .from = {switcher, std::string(half_ports[half])},
                           .to = contents[half].area};
    if (half == 0)
      room_of.to.push_back({tabs_of, std::string(half_ports[0])});
    connect(edit, room_of);
    connect(edit,
            {.name = free_name(edit, std::format("{}-{}", name, tabs_port)),
             .from = contents[half].tabs,
             .to = {{tabs_of, std::format("{}-{}", half_ports[half], tabs_port)}}});
  }
  connect(
      edit,
      {.name = free_name(edit, std::format("{}-{}", VP::short_name(stack), tabs_port)),
       .from = {tabs_of, std::string(tabs_port)},
       .to = tabs.to});
}

// The dock the docking's room fed stays its outermost, as a desk's lines seat the desk
// in it and the desks part its room as it comes back, which its desk.log leaves to it:
// a move that seated another there swaps the two, each taking the other's seat, halves
// and split, so the panels show as the move left them, and the room keeps its name.
void keep_outermost(Edit &edit, const Outermost &was) {
  const VP::View &view = edit.view();
  const std::string now = edit.desk.outermost_of(view).split;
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
  // split's own: x and half, neither half hidden.
  const std::array<std::string, 2> splits{was.split, now};
  std::array<std::string, 2> axes, ratios, hides;
  for (std::size_t at = 0; at < splits.size(); ++at) {
    const VP::Node &node = *view.node(seated_by(splits[at]));
    const std::string_view axis = param_value(node, "split.axis");
    const std::string_view ratio = param_value(node, "split.ratio");
    axes[at] = axis.empty() ? "x" : axis;
    ratios[at] = ratio.empty() ? "0.5" : ratio;
    hides[at] = param_value(node, std::format("split.{}", hides_param));
  }
  // The docks its params name, read before a line renames any.
  std::vector<std::string> maximized =
      docks_kept(view, edit.desk.docking, maximized_param);
  std::vector<std::string> seated = docks_kept(view, edit.desk.docking, seated_param);
  const std::string room = edit.desk.room_of(view)->name;
  for (const VP::Connection &connection : moving)
    send(edit, std::format("disconnect {}", connection.name));
  for (VP::Connection connection : moving) {
    const auto into = std::ranges::find_if(connection.to, seats);
    if (half(connection.from))
      connection.from.node = swapped(connection.from.node);
    for (VP::Endpoint &to : connection.to)
      if (seats(to))
        to.node = swapped(to.node);
    if (connection.name == room && !named(edit.view(), was.room))
      connection.name = was.room;
    else if (connection.name != room && into != connection.to.end())
      connection.name = free_name(edit, VP::short_name(seated_by(into->node)));
    connect(edit, connection);
  }
  for (std::size_t at = 0; at < splits.size(); ++at) {
    send(edit, std::format("param set {} axis {}", splits[at], axes[1 - at]));
    send(edit, std::format("param set {} ratio {}", splits[at], ratios[1 - at]));
    if (hides[at] != hides[1 - at])
      send(edit,
           hides[1 - at].empty()
               ? std::format("param unset {} {}", splits[at], hides_param)
               : std::format(
                     "param set {} {} {}", splits[at], hides_param, hides[1 - at]));
  }
  // Its params name docks so too, each by the place it holds (F-366).
  for (std::vector<std::string> *const kept : {&maximized, &seated})
    for (std::string &split : *kept)
      split = swapped(split);
  keep(edit, maximized_param, docks_named(edit.desk.docking, maximized));
  keep(edit, seated_param, docks_named(edit.desk.docking, seated));
  // And so does a fit waiting for a room: where each seam lay, which the pushes moved,
  // and what they owe.
  for (Spot &spot : edit.later.due.before)
    spot.split = swapped(spot.split);
  for (std::string &split : edit.later.due.moved)
    split = swapped(split);
  for (Owed &owed : edit.later.due.owed)
    owed.split = swapped(owed.split);
}

// What a connection fed, at the node given, it now feeds at the endpoint given, named
// for what it now seats.
void reseat(Edit &edit,
            VP::Connection connection,
            std::string_view node,
            VP::Endpoint to) {
  std::ranges::replace_if(
      connection.to, [&](const VP::Endpoint &end) { return end.node == node; }, to);
  const std::string_view seated = std::string_view(to.node).substr(0, to.node.rfind('.'));
  connection.name = free_name(edit, VP::short_name(seated));
  connect(edit, connection);
}

// A split's halves seat the panel and the target, the panel at the side given, each by
// its seat, a panel's bar or a dock's split.
void seat_halves(Edit &edit,
                 const std::string &split,
                 const std::string &panel,
                 const std::string &target,
                 std::string_view side) {
  const bool first = side == "left" || side == "top";
  const std::array halves_of{first ? panel : target, first ? target : panel};
  for (std::size_t at = 0; at < halves_of.size(); ++at)
    connect(edit,
            {.name = free_name(edit, VP::short_name(halves_of[at])),
             .from = {split, std::string(half_ports[at])},
             .to = {{seat_of(edit.view(), halves_of[at]), std::string(area_port)}}});
}

// A panel no dock seats goes beside the target, in a new dock in the target's place,
// listed before it, so its ground draws first; the dock takes the theme the panel's
// ground takes and the metrics its strip takes, so a drag of its seam keeps each half a
// cell as the docking does. A share the line gives is of the target's place once every
// panel shows, or as it is now in the room a maximize holds; with none it is as it is
// now, as a drop's preview lights it, and only the panels under it give it the room, as
// a move's.
void dock_in(Edit &edit,
             const std::string &panel,
             const std::string &target,
             std::string_view side) {
  const VP::View &view = edit.view();
  const Outermost outermost = edit.desk.outermost_of(view);
  const std::string dock =
      free_node(view, std::format("{}.{}", parent_of(target), dock_recipe));
  std::vector<VP::Connection> grown;
  for (const VP::Connection &connection : view.connections) {
    VP::Connection more{.name = connection.name, .from = connection.from};
    for (const VP::Endpoint &to : connection.to)
      if (to.node == panel + ".rects")
        more.to.push_back({dock + ".rects", to.port});
      else if (to.node == panel + std::string(bar_node) && to.port == font_port)
        more.to.push_back({dock + std::string(split_node), to.port});
    if (!more.to.empty())
      grown.push_back(std::move(more));
  }
  const std::string seat = seat_of(view, target);
  const glm::length_t along = side == "left" || side == "right" ? 0 : 1;
  const bool held = edit.desk.held_room(view, seat);
  const VP::Connection seats = *feeding(view, seat);
  // The new dock counts in the whole the dock it goes into counts in, the outermost
  // for a target it seats, as a desk's docks do.
  const std::optional<Seating> above = seating_of(view, seat);
  const VP::Connection *const whole =
      connection_into(view, above ? above->split : outermost.split, whole_port);
  const float share = ratio_for(edit, view, target, side);
  const float ratio = !whole       ? share
                      : edit.share ? edit.desk.in_shown(view, seat, along, share, held)
                                   : share_in(place_now(view, seat, along), share);
  const std::optional<VP::Connection> wholes =
      whole ? std::optional(VP::Connection{.name = whole->name, .from = whole->from})
            : std::nullopt;
  send(edit,
       std::format("node add {} recipe={} param=split.axis={} param=split.ratio={:.3f}",
                   dock,
                   dock_recipe,
                   along == 0 ? "x" : "y",
                   ratio));
  send(edit, std::format("node move {} {}", dock, target));
  if (wholes)
    connect(edit,
            {.name = wholes->name,
             .from = wholes->from,
             .to = {{dock + std::string(split_node), std::string(whole_port)}}});
  for (const VP::Connection &connection : grown)
    connect(edit, connection);
  send(edit, std::format("disconnect {}", seats.name));
  reseat(edit, seats, seat, {dock + std::string(split_node), std::string(area_port)});
  seat_halves(edit, dock + std::string(split_node), panel, target, side);
  keep_outermost(edit, outermost);
  hold_seated(edit, panel, held);
  make_room(edit, panel);
}

// A new panel holds the content, in a new dock in the target's place (dock_in); the
// panel takes what the one the content left takes, its theme, its font and its atlas,
// but its room and its tabs. It is named for the kind it holds, numbered while a panel
// has that name, as ide.output2-panel, not for the node its content is, as
// ide.output-bar, so its button reads as the manifest's panels' do and panel focus
// finds it by its kind.
void seat_new(Edit &edit,
              const Content &content,
              const std::string &source,
              const std::string &target,
              std::string_view side) {
  const VP::View &view = edit.view();
  const std::string parent(parent_of(target));
  // As move reads it, since a line before the first frame comes before start.
  std::vector<std::string> kinds;
  edit.desk.kinds_in(view, content, kinds);
  const std::string panel = free_node(
      view,
      std::format("{}.{}",
                  parent,
                  kinds.empty() ? edit.desk.content_name(content) : kinds.front()),
      panel_suffix);
  forget_place(edit, panel);
  const std::string own = source + ".";
  std::vector<VP::Connection> grown;
  for (const VP::Connection &connection : view.connections) {
    VP::Connection more{.name = connection.name, .from = connection.from};
    for (const VP::Endpoint &to : connection.to) {
      const bool room = to.node == source + std::string(bar_node) && to.port == area_port;
      if (to.node.starts_with(own) && !room && to.port != items_port)
        more.to.push_back({panel + to.node.substr(source.size()), to.port});
    }
    if (!more.to.empty())
      grown.push_back(std::move(more));
  }
  // From a panel with no strip, as the desks', into one with none.
  send(edit,
       std::format("node add {} recipe={}{}",
                   panel,
                   panel_recipe,
                   stripless(view, source) ? " param=bar.size=0" : ""));
  send(edit, std::format("node move {} {}", panel, edit.desk.docking));
  for (const VP::Connection &connection : grown)
    connect(edit, connection);
  const std::string_view name = edit.desk.content_name(content);
  connect(edit,
          {.name = free_name(edit, std::format("{}-area", name)),
           .from = {panel + std::string(bar_node), std::string(rest_port)},
           .to = content.area});
  connect(edit,
          {.name = free_name(edit, std::format("{}-{}", name, tabs_port)),
           .from = content.tabs,
           .to = {{panel + std::string(tabs_node), std::string(items_port)},
                  {panel + std::string(hit_node), std::string(items_port)}}});
  dock_in(edit, panel, target, side);
}

// A panel holding nothing holds the content: its room, and its tabs in place of what
// fed the panel's while it held nothing, which goes on feeding the rest it fed.
void fill(Edit &edit, const Content &content, const std::string &target) {
  const std::string_view name = edit.desk.content_name(content);
  const std::string tabs = target + std::string(tabs_node);
  const std::string hit = target + std::string(hit_node);
  if (const VP::Connection *const fed = connection_into(edit.view(), tabs, items_port)) {
    VP::Connection rest = *fed; // copied: each edit replaces the view
    std::erase_if(rest.to, [&](const VP::Endpoint &to) {
      return (to.node == tabs || to.node == hit) && to.port == items_port;
    });
    send(edit, std::format("disconnect {}", rest.name));
    if (!rest.to.empty())
      connect(edit, rest);
  }
  connect(edit,
          {.name = free_name(edit, std::format("{}-area", name)),
           .from = {target + std::string(bar_node), std::string(rest_port)},
           .to = content.area});
  connect(edit,
          {.name = free_name(edit, std::format("{}-{}", name, tabs_port)),
           .from = content.tabs,
           .to = {{tabs, std::string(items_port)}, {hit, std::string(items_port)}}});
}

// A content no panel holds goes beside the target, at the side given, in a panel of its
// own, or into its middle, stacked with what it holds, as a tab of its strip, or alone in
// one holding nothing.
void seat_or_join(Edit &edit,
                  const Content &content,
                  const std::string &panel,
                  const std::string &target,
                  std::string_view side) {
  if (side != middle)
    seat_new(edit, content, panel, target, side);
  else if (holds_nothing(edit.view(), target))
    fill(edit, content, target);
  else
    join(edit, content, target);
}

// A content no panel holds takes the place of one that is held, in its panel or its
// stack's half, which is left unconnected, for its new place.
void take_place(Edit &edit, const Content &held, const Content &content) {
  // Copied first: each edit replaces the view these point into.
  const VP::View &view = edit.view();
  VP::Connection room = *feeding(view, held.area.front().node);
  const VP::Connection tabs = *connection_from(view, held.tabs.node, held.tabs.port);
  std::erase_if(room.to, [&](const VP::Endpoint &to) {
    return std::ranges::find(held.area, to) != held.area.end();
  });
  room.to.insert(room.to.begin(), content.area.begin(), content.area.end());
  const std::string_view name = edit.desk.content_name(content);
  send(edit, std::format("disconnect {}", room.name));
  send(edit, std::format("disconnect {}", tabs.name));
  room.name = free_name(edit, std::format("{}-area", name));
  connect(edit, room);
  connect(edit,
          {.name = free_name(edit, std::format("{}-{}", name, tabs_port)),
           .from = content.tabs,
           .to = tabs.to});
}

// A seat hides in the nearest dock above it whose other half shows. Whether one does.
bool hide_seat(Edit &edit, std::string_view seat) {
  const std::optional<Seating> over = hiding(edit.view(), seat);
  if (over)
    send(edit, edit.desk.hides_line(over->split, over->half));
  return over.has_value();
}

// Every dock listed before the panels, each after the dock seating it, from the
// outermost down: a dock draws the ground over its whole area, which covers the seam of
// a dock inside it drawn before it, as one a move put inside a dock listed after it.
// As node moves, which the kept file names, so a restart lists them so too.
void order_docks(Edit &edit) {
  const VP::View &view = edit.view();
  std::vector<std::string> docks;
  std::size_t first_panel = view.nodes.size();
  if (const VP::Connection *const root = edit.desk.room_of(view))
    for (const VP::Endpoint &to : root->to)
      if (to.node != edit.desk.docking)
        nest(view, to, docks, first_panel);
  const auto listed = [&](std::string_view node) {
    return std::ranges::find(view.nodes, node, &VP::Node::name) - view.nodes.begin();
  };
  if (first_panel == view.nodes.size() || docks.empty() ||
      (std::ranges::is_sorted(docks, {}, listed) &&
       static_cast<std::size_t>(listed(docks.back())) < first_panel))
    return;
  const std::string before = view.nodes[first_panel].name; // each edit replaces the view
  for (const std::string &dock : docks)
    send(edit, std::format("node move {} {}", dock, before));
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
// panel shows (F-366). Only the panels under its place give it the room (make_room). What
// a person hid beside it stays hidden where it was.
void move_beside(Edit &edit,
                 const std::string &panel,
                 const std::string &target,
                 std::string_view side) {
  const VP::View &view = edit.view();
  const Outermost outermost = edit.desk.outermost_of(view);
  const VP::Connection *const into = feeding(view, panel + std::string(bar_node));
  const std::string split = into->from.node;
  const std::size_t other = into->from.port == half_ports[0] ? 1 : 0;
  const VP::Connection *const rest = connection_from(view, split, half_ports[other]);
  const VP::Connection *const above = feeding(view, split);
  // Alone in a dock its desk's lines add, as the panel beside it closed: that dock
  // stays, both halves empty, for the kinds those lines seat there (F-381).
  if (!rest && above && split != seat_of(view, target)) {
    const std::string seated = into->name; // copied: an edit replaces the view
    forget_place(edit, panel);
    send(edit, std::format("disconnect {}", seated));
    return dock_in(edit, panel, target, side);
  }
  if (!rest || !above)
    throw std::runtime_error(
        std::format("{} seats {} alone, or has no Rect", split, panel));
  const float ratio = ratio_for(edit, view, target, side);
  const std::string beside =
      split == seat_of(view, target) ? seated_by(rest->to.front().node) : target;
  const std::string seat = seat_of(view, beside);
  const bool across = side == "left" || side == "right";
  const glm::length_t along = across ? 0 : 1;
  const bool held = edit.desk.held_room(view, seat);
  const bool first = side == "left" || side == "top";
  const auto [low, high] = place_now(view, seat_of(view, target), along);
  const float lit = (first ? ratio : 1.0f - ratio) * (high - low);
  // Copied first: each edit replaces the view these point into.
  const VP::Connection into_panel = *into, into_target = *feeding(view, seat),
                       into_rest = *rest, into_split = *above;
  const bool sibling = into_target.name == into_rest.name;
  const std::optional<Seating> was = seating_of(view, panel + std::string(bar_node));
  const bool hid = !sibling && was && edit.desk.put_away(view, *was, other);
  forget_place(edit, panel);
  send(edit, std::format("disconnect {}", into_panel.name));
  send(edit, std::format("disconnect {}", into_rest.name));
  if (!sibling) {
    send(edit, std::format("disconnect {}", into_split.name));
    send(edit, std::format("disconnect {}", into_target.name));
    reseat(edit, into_split, split, into_rest.to.front());
    reseat(edit, into_target, seat, {split, std::string(area_port)});
  }
  seat_halves(edit, split, panel, beside, side);
  send(edit, std::format("param set {} axis {}", split, across ? "x" : "y"));
  // Its dock comes with it, showing both, whichever half it hid where it was.
  if (!held_param(edit.view(), split, hides_param).empty())
    send(edit, std::format("param unset {} {}", split, hides_param));
  if (hid)
    hide_seat(edit, into_rest.to.front().node);
  // In a whole, of its place read as the lines left it.
  const VP::View &moved = edit.view();
  const auto [from, to] = place_now(moved, split, along);
  send(edit,
       std::format("param set {} ratio {:.3f}",
                   split,
                   !connected(moved, split, whole_port) ? ratio
                   : edit.share ? edit.desk.in_shown(moved, split, along, ratio, held)
                                : share_in({0.0f, 1.0f}, first ? from + lit : to - lit)));
  keep_outermost(edit, outermost);
  hold_seated(edit, panel, held);
  make_room(edit, panel);
}

// The dock seating the panel goes, its other half taking its place, hidden there where a
// person hid it. One its desk's lines add stays, its half empty, which gets none of its
// room: those lines seat their kind there as it comes back, and the desks part a desk's
// room in its root.
void leave(Edit &edit, const std::string &panel) {
  const VP::View &view = edit.view();
  const std::string split = feeding(view, panel + std::string(bar_node))->from.node;
  const std::string_view half = feeding(view, panel + std::string(bar_node))->from.port;
  const std::size_t other = half == half_ports[0] ? 1 : 0;
  const VP::Connection *const rest = connection_from(view, split, half_ports[other]);
  if (edit.desk.manifest && edit.desk.in_manifest(parent_of(split)))
    return;
  const VP::Connection *const above = feeding(view, split);
  if (!rest || !above)
    throw std::runtime_error(
        std::format("{} seats {} alone, or has no Rect", split, panel));
  const VP::Connection seats = *above;
  const VP::Endpoint kept = rest->to.front();
  const std::optional<Seating> was = seating_of(view, panel + std::string(bar_node));
  const bool hid = was && edit.desk.put_away(view, *was, other);
  send(edit, std::format("node remove keep {}", parent_of(split)));
  if (named(edit.view(), seats.name))
    send(edit, std::format("disconnect {}", seats.name));
  reseat(edit, seats, split, kept);
  if (hid)
    hide_seat(edit, kept.node);
}

// A stack lets go of a half's content, which it returns unconnected, for its new
// place: the other half's takes the stack's place, its room and its tabs, in a panel or
// in a stack's half.
Content let_go(Edit &edit, const std::string &stack, std::size_t half) {
  const VP::View &view = edit.view();
  const std::optional<Content> going = half_of(view, stack, half);
  const std::optional<Content> staying = half_of(view, stack, 1 - half);
  const VP::Connection *const room = feeding(view, stack + std::string(switch_node));
  const VP::Connection *const tabs =
      connection_from(view, stack + std::string(switch_tabs_node), tabs_port);
  if (!going || !staying || !room || !tabs)
    throw std::runtime_error(std::format("{} holds no content in a half", stack));
  const VP::Connection into_room = *room; // copied: each edit replaces the view
  const VP::Connection out_tabs = *tabs;
  send(edit, std::format("node remove keep {}", stack));
  connect(edit, {.name = into_room.name, .from = into_room.from, .to = staying->area});
  const std::string named_tabs =
      std::format("{}-{}", edit.desk.content_name(*staying), tabs_port);
  connect(
      edit,
      {.name = free_name(edit, named_tabs), .from = staying->tabs, .to = out_tabs.to});
  return *going;
}

// The stack the panel holds goes, the content it hid taking its place in the panel;
// the content it showed, which it returns, is left unconnected, for its new place.
Content unstack(Edit &edit, const std::string &panel) {
  const VP::View &view = edit.view();
  const std::string stack = stack_of(view, *content_of(view, panel));
  return let_go(edit, stack, edit.desk.shown_of(view, stack));
}

// A panel its desk's lines brought back finding its place taken, as another panel moved
// there while it was gone, gets another: the half of a dock no panel is in, as its own
// close left the one it was in, else beside the panel with the most room, which shares
// it, along its longer side; false with neither (F-380).
bool find_place(Edit &edit, const std::string &panel) {
  const VP::View &view = edit.view();
  std::vector<std::string> docks;
  std::size_t first_panel = view.nodes.size();
  if (const VP::Connection *const root = feeding(view, edit.desk.docking))
    for (const VP::Endpoint &to : root->to)
      if (to.node != edit.desk.docking)
        nest(view, to, docks, first_panel);
  for (const std::string &dock : docks)
    for (const std::string_view half : half_ports)
      if (!connection_from(view, dock + std::string(split_node), half)) {
        connect(edit,
                {.name = free_name(edit, VP::short_name(panel)),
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
  const auto widest = std::ranges::max_element(edit.desk.laid_out, {}, room_of);
  if (widest == edit.desk.laid_out.end() || room_of(*widest) == 0)
    return false;
  const glm::uvec2 extent = widest->area.extent;
  const std::string target = widest->panel; // copied: a line may seat them anew
  dock_in(edit, panel, target, extent.x >= extent.y ? "right" : "bottom");
  order_docks(edit);
  return true;
}

// The panel holding alone the content whose room the node takes goes, the dock seating
// it giving its other half its place, or from a stack the stack goes, leaving its
// panel, or the stack it is in, as of three tabs, the content beside it (F-383).
void remove_seated(Edit &edit, std::string_view node) {
  const VP::View &view = edit.view();
  const VP::Connection *const area = feeding(view, node);
  const std::string room = area ? area->from.node : std::string();
  const std::string port = area ? area->from.port : std::string();
  if (room.ends_with(bar_node) && port == rest_port) {
    const std::string panel = room.substr(0, room.size() - bar_node.size());
    leave(edit, panel);
    send(edit, std::format("node remove keep {}", panel));
  } else if (room.ends_with(switch_node)) {
    let_go(edit,
           room.substr(0, room.size() - switch_node.size()),
           port == half_ports[1] ? 1 : 0);
  }
}

} // namespace
