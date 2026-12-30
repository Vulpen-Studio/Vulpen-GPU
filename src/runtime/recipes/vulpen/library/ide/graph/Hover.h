#pragma once

#include "contracts/Item.h"
#include "contracts/Rect.h"
#include "contracts/Relation.h"
#include "runtime/View.h"
#include "shared/PanZoom.h"
#include "shared/Tips.h"
#include "Boxes.h"
#include "Layout.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: which curves the pointer is over,
// and the tip that tells a developer what they stand for.
namespace {

// "And in the fourth watch of the night Jesus went unto them, walking on the sea."
// Matthew 14:25

constexpr float curve_reach = 4.0f; // how near the pointer comes to be over a curve

// A curve near a point, by its end, with how near it is.
using Near = std::pair<float, std::size_t>;

// How far a point is from a straight piece of a curve.
float away(glm::vec2 point, glm::vec2 from, glm::vec2 to) {
  const glm::vec2 along = to - from;
  const float length = glm::dot(along, along);
  const float t = length > 0.0f
                      ? std::clamp(glm::dot(point - from, along) / length, 0.0f, 1.0f)
                      : 0.0f;
  return glm::length(point - (from + along * t));
}

// The ends whose curves pass within curve_reach pixels of a point on screen, each with
// how near, measured as drawn: along its lines, or, not manhattan, from its first
// waypoint to its last; the nearest first, so every curve of a lane the pointer is over,
// as many share one, is found, not only the one drawn over the others. The graph shows at
// the area's offset, moved and zoomed.
void curves_near(std::span<const Route> routes,
                 std::span<const glm::vec2> waypoints,
                 bool manhattan,
                 const PanZoom &pan_zoom,
                 glm::vec2 offset,
                 glm::vec2 point,
                 std::vector<Near> &near) {
  near.clear();
  for (std::size_t end = 0; end < routes.size(); ++end) {
    float least = std::numeric_limits<float>::max();
    const std::span<const glm::vec2> way =
        waypoints.subspan(routes[end].first, routes[end].count);
    const auto near_line = [&](glm::vec2 from, glm::vec2 to) {
      least = std::min(least,
                       away(point,
                            offset + pan_zoom.on_screen(from),
                            offset + pan_zoom.on_screen(to)));
    };
    if (!manhattan && way.size() > 1)
      near_line(way.front(), way.back());
    for (std::size_t at = 0; manhattan && at + 1 < way.size(); ++at)
      near_line(way[at], way[at + 1]);
    if (least <= curve_reach)
      near.emplace_back(least, end);
  }
  std::ranges::sort(near);
}

// The cells a tip leaves either side of its rows inside the area, two a side.
constexpr std::int32_t tip_margin = 4;

// What the curve of an end joins, on a row: a connection's name and its writer, or a
// relation's layer and the rows it joins, from what is used to what uses it, as the row
// of a header to the box of a file including it.
std::string joins(const Boxes &boxes, std::size_t end) {
  const End &told = boxes.ends[end];
  if (told.layer == VP_VIEW::Layer::flow)
    return told.wire < boxes.connections.size()
               ? std::format("connection {} from {}",
                             boxes.connections[told.wire].name,
                             boxes.connections[told.wire].from.text())
               : std::string();
  const auto title = [&](std::size_t box, std::size_t row) {
    return row == title_row
               ? boxes.boxes[box].title
               : rows_in(boxes, box)[row].text + rows_in(boxes, box)[row].written;
  };
  return std::format("{}: {} to {}",
                     VP_VIEW::layer_names[static_cast<std::size_t>(told.layer)],
                     title(told.from, told.from_row),
                     title(told.to, told.to_row));
}

// Whether a relation is of what a manifest gives a node or counts for it, of which each
// of its two files declares a side: a count, or a param with what the file reached
// declares.
bool two_sided(const VP_VIEW::Relation &relation) {
  return relation.layer == VP_VIEW::Layer::runs || !relation.taken.empty();
}

// A row of a tip, once: one it holds already is not said again, as two files taking one
// param share what the manifest declares.
void say_once(VP_VIEW::Items &tip, std::string row) {
  if (std::ranges::find(tip, row, &VP_VIEW::Item::label) == tip.end())
    tip.push_back({.label = std::move(row)});
}

// What each side declares of what a manifest gives a node or counts for it, a row a side:
// the manifest, at its line, the value, or how many times; and the file reached, at its
// line, the name taking the value, or the runs a workgroup and the workgroups that
// makes, or that the count is no multiple of them, which the engine refuses, or nothing,
// as a .vert of its vertices. A param and a count are told in the same order, so the two
// read apart.
void tell_sides(VP_VIEW::Items &tip,
                const VP_VIEW::Relation &relation,
                const std::filesystem::path &base) {
  const auto named = [&](const std::string &file) {
    return std::filesystem::path(file).lexically_proximate(base).generic_string();
  };
  const auto [word, count] = count_said(relation.said);
  const bool counts = relation.layer == VP_VIEW::Layer::runs && word;
  say_once(tip,
           std::format("{}:{} declares {}: {}",
                       named(relation.from),
                       relation.line,
                       relation.said,
                       counts ? word->counts : std::string_view("the value")));
  if (relation.taken.empty())
    return say_once(tip, std::format("{} declares nothing for it", named(relation.to)));
  std::string taking =
      std::format("{}:{} declares {}: {}",
                  named(relation.to),
                  relation.taken_line,
                  relation.taken,
                  counts ? "the runs a workgroup" : "the same name takes it");
  const std::string_view taken = relation.taken;
  const std::optional<std::uint32_t> runs = VP::number_in<std::uint32_t>(count);
  const std::optional<std::uint32_t> size = VP::number_in<std::uint32_t>(
      VP::trim(taken.substr(std::min(taken.find('=') + 1, taken.size()))));
  if (counts && runs && size && *size != 0)
    taking +=
        *runs % *size == 0
            ? std::format(", so {} workgroup{}", *runs / *size, *runs == *size ? "" : "s")
            : std::format(", which {} is no multiple of", *runs);
  say_once(tip, std::move(taking));
}

// What comes of the two sides, a row each: what each run gets, and what a change alters.
void tell_outcome(VP_VIEW::Items &tip, const VP_VIEW::Relation &relation) {
  const auto [word, count] = count_said(relation.said);
  if (relation.layer != VP_VIEW::Layer::runs || !word) {
    say_once(tip, "each run reads the same value");
    say_once(tip, "a change alters what each run works out, not how often it runs");
    return;
  }
  say_once(tip,
           std::format("each {} gets its own number, {}, {}",
                       word->each,
                       word->builtin,
                       run_numbers(count)));
  say_once(tip, std::format("a change alters {}", word->alters));
}

// What the curve of an end stands for, a row an Item: a connection's name, its writer
// and its readers, as the manifest names them; or what it joins, then each relation it
// draws, the file that says it, named from base, the line that says it, and what there
// names the other; or, of what a manifest gives a node or counts for it, what each side
// declares, and after every relation's sides, what comes of them.
void tell(VP_VIEW::Items &tip,
          const Boxes &boxes,
          std::size_t end,
          std::span<const VP_VIEW::Relation> relations,
          const std::filesystem::path &base) {
  const End &told = boxes.ends[end];
  if (told.layer == VP_VIEW::Layer::flow) {
    if (told.wire >= boxes.connections.size())
      return;
    const VP::Connection &connection = boxes.connections[told.wire];
    tip.push_back({.label = std::format("connection {}", connection.name)});
    tip.push_back({.label = std::format("from {}", connection.from.text())});
    for (const VP::Endpoint &reader : connection.to)
      tip.push_back({.label = std::format("to {}", reader.text())});
    return;
  }
  tip.push_back({.label = joins(boxes, end)});
  for (const std::size_t at : boxes.told[end])
    if (at < relations.size() && two_sided(relations[at]))
      tell_sides(tip, relations[at], base);
    else if (at < relations.size())
      tip.push_back({.label = std::format("{}:{} {}",
                                          std::filesystem::path(relations[at].from)
                                              .lexically_proximate(base)
                                              .generic_string(),
                                          relations[at].line,
                                          relations[at].said)});
  for (const std::size_t at : boxes.told[end])
    if (at < relations.size() && two_sided(relations[at]))
      tell_outcome(tip, relations[at]);
}

// A box's name or one of its rows, whole, where the box cuts it short at its end, a cell
// in from either edge, as the graph draws them: a row with a port read and a port
// written, side by side a cell apart, the two two blanks apart; one set in without the
// blanks it starts with; empty while it shows whole. The cells are those of the layout.
std::string cut_short(const Boxes &boxes,
                      const Placed &placed,
                      std::size_t at,
                      std::size_t row,
                      glm::uvec2 cell) {
  if (cell.x == 0)
    return {};
  const auto room = static_cast<std::size_t>(
      std::max(static_cast<std::int32_t>(placed.extent.x) -
                   2 * name_margin * static_cast<std::int32_t>(cell.x),
               0) /
      static_cast<std::int32_t>(cell.x));
  if (row == title_row)
    return boxes.boxes[at].title.size() > room ? boxes.boxes[at].title : std::string();
  if (row >= boxes.boxes[at].rows)
    return {};
  const BoxRow &shown = rows_in(boxes, at)[row];
  const bool both = !shown.text.empty() && !shown.written.empty();
  if (shown.text.size() + shown.written.size() + (both ? 1 : 0) <= room)
    return {};
  return both ? std::format("{}  {}", shown.text, shown.written)
              : std::string(VP::trim(shown.text + shown.written));
}

// The names a box lists past those it shows, two blanks apart, as many a row as fit in
// width characters, a name too long for one on a row of its own: a row's, or a port's,
// which is all a row of what lies outside names.
void tell_more(VP_VIEW::Items &tip, std::span<const BoxRow> rows, std::size_t width) {
  for (const BoxRow &row : rows) {
    const std::string &name = row.text.empty() ? row.written : row.text;
    if (!tip.empty() && tip.back().label.size() + 2 + name.size() <= width)
      tip.back().label.append("  ").append(name);
    else
      tip.push_back({.label = name});
  }
}

// What the view says of the node or the hosted view a box is, a row an Item: where its
// section of the manifest starts, and its words, its params among them, as the manifest's
// box shows them; then what each connection brings it and takes from it. None of a node a
// recipe brings, which the manifest names nowhere, but its connections.
void tell_node(VP_VIEW::Items &tip, const Boxes &boxes, const Box &box) {
  const std::vector<ManifestRows::Place> &places = boxes.manifest.places;
  const auto place =
      std::ranges::find(places,
                        std::format("{} {}", box.view ? "view" : "node", box.name),
                        &ManifestRows::Place::said);
  if (place != places.end()) {
    const auto rows = std::span(boxes.manifest.rows).subspan(place->first, place->count);
    tip.push_back({.label = std::format(
                       "{}:{} {}", manifest_name, rows.front().line, place->said)});
    for (const ManifestRow &row : rows.subspan(1))
      tip.push_back({.label = std::string(VP::trim(row.shown.text))});
  }
  const auto inside = [&](const VP::Endpoint &end) {
    return VP::within(end.node, box.name);
  };
  // As the box's row names a port, past the box's own name.
  const auto port = [&](const VP::Endpoint &end) {
    return end.view() ? std::string(window_port) : end.text().substr(box.name.size() + 1);
  };
  for (const VP::Connection &connection : boxes.connections) {
    const bool writes = inside(connection.from);
    std::string to;
    for (const VP::Endpoint &reader : connection.to)
      if (inside(reader) && !writes)
        tip.push_back({.label = std::format(
                           "reads {} from {}", port(reader), connection.from.text())});
      else if (!inside(reader) && writes)
        to.append(to.empty() ? "" : ", ").append(reader.text());
    if (!to.empty())
      tip.push_back({.label = std::format("writes {} to {}", port(connection.from), to)});
  }
}

} // namespace
