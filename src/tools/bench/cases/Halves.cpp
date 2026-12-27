#include "shared/Halves.h"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's shared/Halves.h: how a dock lays out, so the split and bar parts lay it
// out, and the docking part finds where each panel and seam shows, alike. A desk's docks
// count their ratios in its room, so a seam dragged moves alone (F-366): the desk below
// is docks.log's, each recipe unfolded as the view runs it, in a room of 1280 by 696
// below a menubar, a cell 8 by 16.

namespace VP::bench {

namespace domain {
// An axis, 0 for x and 1 for y, as glm indexes a vector.
struct Axis {};
// A share from 0 to 1, as the split part takes its ratio param.
struct Share {};
// A bar's size as the bar part takes its param: whole text cells, or a share under 1.
struct BarSize {};
} // namespace domain

template <> struct Gen<domain::Axis> {
  using type = glm::length_t;
  static std::vector<glm::length_t> edges() {
    return {0, 1};
  }
  static glm::length_t random(Random &random) {
    return static_cast<glm::length_t>(random.below(2));
  }
};

template <> struct Gen<domain::Share> {
  using type = float;
  static std::vector<float> edges() {
    return {0.5f, 0.0f, 1.0f, 0.001f, 0.999f, 0.25f, 0.3333333f};
  }
  static float random(Random &random) {
    return static_cast<float>(random.below(1001)) / 1000.0f;
  }
};

template <> struct Gen<domain::BarSize> {
  using type = float;
  static std::vector<float> edges() {
    return {1.0f,
            0.0f,
            0.25f,
            0.999f,
            2.0f,
            24.0f,
            4294967040.0f,
            4294967296.0f,
            std::numeric_limits<float>::infinity()};
  }
  static float random(Random &random) {
    return random.below(4) == 0 ? static_cast<float>(random.below(1000)) / 1000.0f
                                : static_cast<float>(random.below(200));
  }
};

template <> struct Shown<::Halves> {
  static std::string text(const ::Halves &split, Names &names) {
    return std::format("{} | {} | {}",
                       show(split.first, names),
                       show(split.seam, names),
                       show(split.second, names));
  }
};

template <> struct Shown<Cut> {
  static std::string text(const Cut &cut, Names &) {
    return std::format("{} at {}", cut.along == 0 ? "x" : "y", cut.ratio);
  }
};

template <> struct Shown<BarCut> {
  static std::string text(const BarCut &cut, Names &names) {
    return std::format("{} | {}", show(cut.strip, names), show(cut.rest, names));
  }
};

namespace {

using worlds::connection;
using worlds::node;

constexpr VP_VIEW::Rect desk_room{.offset = {0, 24}, .extent = {1280, 696}};
constexpr glm::uvec2 desk_cell{8, 16};
constexpr std::string_view desk_root = "ide.desks.cli.dock.split";

// A dock's split in a desk: its short name, axis and ratio, and what each half seats, a
// dock's split or a panel's bar, as top.split or tree-panel.bar.
struct Dock {
  std::string name;
  std::string axis;
  float ratio = 0.5f;
  std::array<std::string, 2> seats;
};

// A desk of docks, each recipe unfolded as the view runs it, the first the outermost: a
// split's axis and ratio its own, its halves seating what they name, and each split
// counting in the desk's room, as docks.log connects them, but those named alone.
View docks(const std::vector<Dock> &splits, std::vector<std::string> alone = {}) {
  View made{.name = "ide"};
  std::vector<std::string> wholes;
  for (const Dock &dock : splits) {
    const std::string split = std::format("ide.desks.cli.{}.split", dock.name);
    made.nodes.push_back(
        node(split, {{"axis", dock.axis}, {"ratio", std::format("{}", dock.ratio)}}));
    if (std::ranges::find(alone, dock.name) == alone.end())
      wholes.push_back(split + ".whole");
    for (std::size_t half = 0; half < half_ports.size(); ++half) {
      const std::string seat = std::format("ide.desks.cli.{}", dock.seats[half]);
      if (seat.ends_with(".bar"))
        made.nodes.push_back(node(seat, {{"size", "1"}}));
      const std::string from = std::format("{}.{}", split, half_ports[half]);
      made.connections.push_back(connection(from, from, {seat + ".area"}));
    }
  }
  made.connections.push_back(connection("whole", "ide.desks.cli.whole.first", wholes));
  return made;
}

// The desk docks.log lays out, with the ratios given in place of its own.
View desk(float dock = 0.65f,
          float top = 0.5f,
          float left = 0.125f,
          float side = 0.325f) {
  return docks({{"dock", "y", dock, {"top.split", "terminal-panel.bar"}},
                {"top", "x", top, {"left.split", "side.split"}},
                {"left", "x", left, {"tree-panel.bar", "editor-panel.bar"}},
                {"side", "y", side, {"graph-panel.bar", "output-panel.bar"}}});
}

// A desk more panels moved in: two y seams in the dock's first half, at 0.2 beside the
// tree and the graph's at 0.325, and an x seam in the left dock's second half, the
// editor beside the output at 0.313, as a move of the output left of the editor makes.
View busy() {
  return docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
                {"top", "x", 0.5f, {"left.split", "side.split"}},
                {"left", "x", 0.125f, {"stack.split", "pair.split"}},
                {"stack", "y", 0.2f, {"tree-panel.bar", "files-panel.bar"}},
                {"pair", "x", 0.313f, {"output-panel.bar", "editor-panel.bar"}},
                {"side", "y", 0.325f, {"graph-panel.bar", "notes-panel.bar"}}});
}

// Each node of a desk and the Rect it lays out in, a split's halves as halves puts them,
// in the room for one counting in it, else in its own area, from the outermost given the
// room.
void lay(const View &view,
         const std::string &node,
         const VP_VIEW::Rect &area,
         const VP_VIEW::Rect &room,
         std::vector<std::pair<std::string, VP_VIEW::Rect>> &laid) {
  laid.emplace_back(node, area);
  const std::optional<Cut> cut = cut_of(view, node);
  if (!cut)
    return;
  const ::Halves cut_in = halves(
      area, connected(view, node, whole_port) ? room : area, cut->along, cut->ratio);
  for (std::size_t half = 0; half < half_ports.size(); ++half)
    if (const Connection *const seats = connection_from(view, node, half_ports[half]))
      for (const Endpoint &to : seats->to)
        lay(view, to.node, half == 0 ? cut_in.first : cut_in.second, room, laid);
}

std::vector<std::pair<std::string, VP_VIEW::Rect>>
laid_out(const View &view, const VP_VIEW::Rect &room = desk_room) {
  std::vector<std::pair<std::string, VP_VIEW::Rect>> laid;
  lay(view, std::string(desk_root), room, room, laid);
  return laid;
}

// Each panel's Rect in a desk, as its splits lay it out in the room, by its kind.
std::string
panels(const View &view, Names &names, const VP_VIEW::Rect &room = desk_room) {
  std::string text;
  for (const auto &[node, rect] : laid_out(view, room))
    if (node.ends_with("-panel.bar")) {
      const std::string_view kind = std::string_view(node).substr(
          std::string_view("ide.desks.cli.").size(),
          node.size() - std::string_view("ide.desks.cli.-panel.bar").size());
      text.append(text.empty() ? "" : ", ")
          .append(std::format("{} {}", kind, show(rect, names)));
    }
  return text;
}

// A split's ratio set in a view, as the docking part's param set line sets it.
void write_ratio(View &view, std::string_view split, float ratio) {
  for (Node &each : view.nodes)
    if (each.name == split)
      for (Param &param : each.params)
        if (param.key == "ratio")
          param.value = std::format("{:.3f}", ratio);
}

// The view with the ratios given set, as the docking part's param set lines set them.
View with(View view, const std::vector<std::pair<std::string, float>> &ratios) {
  for (const auto &[split, ratio] : ratios)
    for (Node &each : view.nodes)
      if (each.name == split)
        for (Param &param : each.params)
          if (param.key == "ratio")
            param.value = std::format("{:.3f}", ratio);
  return view;
}

} // namespace

void cases(Bench &bench) {
  bench.sweep("Halves.h/part_of", part_of, domain::Type{}, domain::Axis{});
  bench.holds(
      "Halves.h/part_of",
      "a start of 0 or more never puts the part before the area, and one below 0 never "
      "after it",
      [](const VP_VIEW::Rect &area,
         glm::length_t along,
         std::int32_t start,
         std::int32_t length) {
        const VP_VIEW::Rect part = part_of(area, along, start, length);
        return start >= 0 ? part.offset[along] >= area.offset[along]
                          : part.offset[along] <= area.offset[along];
      },
      domain::Type{},
      domain::Axis{},
      domain::Type{},
      domain::Type{});

  bench.sweep(
      "Halves.h/halves",
      static_cast<::Halves (*)(const VP_VIEW::Rect &, glm::length_t, float)>(halves),
      domain::Type{},
      domain::Axis{});
  bench.holds(
      "Halves.h/halves",
      "for a share from 0 to 1: the first, the seam and the second fill the area along "
      "the axis in turn, each whole across it",
      [](const VP_VIEW::Rect &area, glm::length_t along, float ratio) {
        constexpr std::uint32_t widest = 1U << 30; // no area is a billion pixels long
        if (area.extent[along] > widest)
          return true;
        const ::Halves split = halves(area, along, ratio);
        const glm::length_t across = 1 - along;
        const auto starts = [&](const VP_VIEW::Rect &part, std::int64_t at) {
          return part.offset[along] == at && part.offset[across] == area.offset[across] &&
                 part.extent[across] == area.extent[across];
        };
        const std::int64_t start = area.offset[along];
        return starts(split.first, start) &&
               starts(split.seam, start + split.first.extent[along]) &&
               starts(split.second,
                      start + split.first.extent[along] + split.seam.extent[along]) &&
               std::uint64_t{split.first.extent[along]} + split.seam.extent[along] +
                       split.second.extent[along] ==
                   area.extent[along];
      },
      domain::Type{},
      domain::Axis{},
      domain::Share{});

  bench.holds(
      "Halves.h/halves",
      "for a share from 0 to 1 and a whole holding the area: the halves fill the area in "
      "turn, and the seam starts where the whole puts it, else at the area's nearer end",
      [](const VP_VIEW::Rect &area,
         const VP_VIEW::Rect &whole,
         glm::length_t along,
         float ratio) {
        constexpr std::uint32_t widest = 1U << 30; // no area is a billion pixels long
        const std::int64_t start = area.offset[along];
        const std::int64_t end = start + area.extent[along];
        if (whole.extent[along] > widest || whole.offset[along] > start ||
            std::int64_t{whole.offset[along]} + whole.extent[along] < end)
          return true;
        const ::Halves split = halves(area, whole, along, ratio);
        const std::int64_t seam = split.seam.offset[along];
        return split.first.offset[along] == start &&
               seam == start + split.first.extent[along] &&
               split.second.offset[along] == seam + split.seam.extent[along] &&
               split.second.offset[along] + split.second.extent[along] == end &&
               seam == std::clamp(seam_at(whole, along, ratio),
                                  start,
                                  end - split.seam.extent[along]);
      },
      domain::Type{},
      domain::Type{},
      domain::Axis{},
      domain::Share{});
  // docks.log's desk, each panel's Rect; then one seam moved, the others staying; a seam
  // the whole puts past its split's area leaves the half there none.
  bench.check("Halves.h/halves", [](Rows &rows) {
    rows.row(std::format("as laid: {}", panels(desk(), rows.names())));
    rows.row(std::format("top at 0.3: {}", panels(desk(0.65f, 0.3f), rows.names())));
    rows.row(std::format("dock at 0.4: {}", panels(desk(0.4f), rows.names())));
    rows.row(std::format("left at 0.6, past top's seam: {}",
                         panels(desk(0.65f, 0.5f, 0.6f), rows.names())));
    rows.row(std::format("top at 1, the side hidden: {}",
                         panels(desk(0.65f, 1.0f), rows.names())));
  });

  bench.sweep(
      "Halves.h/seam_at", seam_at, domain::Type{}, domain::Axis{}, domain::Share{});

  bench.check("Halves.h/cut_of", [](Rows &rows) {
    View view = desk();
    view.nodes.push_back(node("list", {{"axis", "y"}}));
    view.nodes.push_back(node("odd", {{"axis", "z"}, {"ratio", "x"}}));
    for (const char *name : {"ide.desks.cli.side.split",
                             "ide.desks.cli.top.split",
                             "ide.desks.cli.tree-panel.bar",
                             "list",
                             "odd",
                             "gone"})
      rows.row(std::format("{} -> {}", name, show(cut_of(view, name), rows.names())));
  });

  // The seam nearest a split's own inside each half, along its axis: through a split of
  // the other axis, the largest of two in a first half, the least of two in a second,
  // none in a half a ratio of 0 or 1 hides, nor from a split counting in no whole, though
  // from the splits inside it.
  bench.check("Halves.h/nearest_in", [](Rows &rows) {
    const auto nearest = [&](const View &view,
                             std::string_view split,
                             glm::length_t along,
                             std::string_view what) {
      std::array<std::optional<float>, 2> found;
      for (std::size_t half = 0; half < found.size(); ++half)
        nearest_in(view,
                   std::format("ide.desks.cli.{}.split", split),
                   half,
                   along,
                   cut_of,
                   found[half],
                   half);
      rows.row(std::format("{}, {}: first {}, second {}",
                           split,
                           what,
                           show(found[0], rows.names()),
                           show(found[1], rows.names())));
    };
    nearest(desk(), "top", 0, "as laid");
    nearest(desk(), "dock", 1, "as laid, through top along x");
    nearest(desk(0.65f, 1.0f), "dock", 1, "the side hidden");
    nearest(desk(0.65f, 0.5f, 0.0f), "top", 0, "the tree hidden");
    nearest(desk(), "left", 0, "panels alone");
    nearest(busy(), "dock", 1, "two y seams in its first half");
    nearest(busy(), "top", 0, "two x seams in its first half");
    nearest(busy(), "left", 0, "the editor's seam in its second half");
    nearest(docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
                   {"top", "x", 0.5f, {"left.split", "side.split"}},
                   {"left", "x", 0.125f, {"tree-panel.bar", "editor-panel.bar"}},
                   {"side", "y", 0.325f, {"graph-panel.bar", "output-panel.bar"}}},
                  {"side"}),
            "dock",
            1,
            "the side counting in no whole");
    nearest(docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
                   {"top", "x", 0.5f, {"left.split", "side.split"}},
                   {"left", "x", 0.125f, {"tree-panel.bar", "editor-panel.bar"}},
                   {"side", "y", 0.325f, {"graph-panel.bar", "lower.split"}},
                   {"lower", "y", 0.5f, {"output-panel.bar", "notes-panel.bar"}}},
                  {"side"}),
            "dock",
            1,
            "a y seam inside the side, which counts in no whole");
    // The editor beside the output at 0.313, and beside the notes at 0.4 inside it.
    nearest(docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
                   {"top", "x", 0.5f, {"left.split", "side.split"}},
                   {"left", "x", 0.125f, {"tree-panel.bar", "pair.split"}},
                   {"pair", "x", 0.313f, {"output-panel.bar", "inner.split"}},
                   {"inner", "x", 0.4f, {"editor-panel.bar", "notes-panel.bar"}},
                   {"side", "y", 0.325f, {"graph-panel.bar", "files-panel.bar"}}}),
            "left",
            0,
            "two x seams in its second half");
  });

  // Each seam dragged from its ratio toward another, kept so the panels beside it keep a
  // cell as far as the nearest seam inside each half, or its area's edge; every other
  // seam stays. A seam already past a bound, as one moved while a nested one hid leaves
  // it, stays until the drag moves it toward room, never across that seam.
  bench.check("Halves.h/kept_beside", [](Rows &rows) {
    const auto drag =
        [&](const View &view, std::string_view split, float to, std::string_view what) {
          const std::string name = std::format("ide.desks.cli.{}.split", split);
          const auto laid = laid_out(view);
          const VP_VIEW::Rect area =
              std::ranges::find(laid, name, &std::pair<std::string, VP_VIEW::Rect>::first)
                  ->second;
          const Cut cut = *cut_of(view, name);
          const float kept = kept_beside(
              view, name, area, desk_room, cut, to, desk_cell[cut.along], cut_of);
          rows.row(std::format("{} from {} to {}, {} -> {}: {}",
                               split,
                               cut.ratio,
                               to,
                               what,
                               kept,
                               panels(with(view, {{name, kept}}), rows.names())));
        };
    drag(desk(), "top", 0.01f, "past the tree's seam");
    drag(desk(), "top", 0.3f, "free");
    drag(desk(), "top", 0.99f, "to the room's edge");
    drag(desk(), "left", 0.6f, "past top's seam");
    drag(desk(), "left", 0.001f, "to the room's edge");
    drag(desk(), "dock", 0.05f, "past the graph's seam");
    drag(desk(), "dock", 0.999f, "to the room's edge");
    drag(desk(0.65f, 1.0f), "dock", 0.05f, "the side hidden");
    drag(desk(), "side", 0.9f, "past the dock's seam");
    drag(busy(), "dock", 0.05f, "past the larger of two y seams above");
    drag(busy(), "left", 0.5f, "past the editor's seam in its second half");
    // The graph's seam lies past the dock's, as a drag while the side hid leaves it.
    drag(
        desk(0.65f, 0.5f, 0.125f, 0.95f), "dock", 0.5f, "the graph's seam past it, away");
    drag(desk(0.65f, 0.5f, 0.125f, 0.95f),
         "dock",
         0.9f,
         "the graph's seam past it, toward");
    // Between the tree's seam at 0.11 and the editor's at 0.125 no two cells fit.
    const View narrow =
        docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
               {"top", "x", 0.5f, {"left.split", "side.split"}},
               {"left", "x", 0.12f, {"inner.split", "pair.split"}},
               {"inner", "x", 0.11f, {"tree-panel.bar", "files-panel.bar"}},
               {"pair", "x", 0.125f, {"editor-panel.bar", "output-panel.bar"}},
               {"side", "y", 0.325f, {"graph-panel.bar", "notes-panel.bar"}}});
    drag(narrow, "left", 0.5f, "no room for two cells, right");
    drag(narrow, "left", 0.0f, "no room for two cells, left toward midway");
    // Between the tree's seam at 0.107 and the editor's at 0.123, midway rounds below the
    // least a cell from the tree's: from past it, the drag stops midway.
    drag(docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
                {"top", "x", 0.5f, {"left.split", "side.split"}},
                {"left", "x", 0.12f, {"inner.split", "pair.split"}},
                {"inner", "x", 0.107f, {"tree-panel.bar", "files-panel.bar"}},
                {"pair", "x", 0.123f, {"editor-panel.bar", "output-panel.bar"}},
                {"side", "y", 0.325f, {"graph-panel.bar", "notes-panel.bar"}}}),
         "left",
         0.0f,
         "no room for two cells, left to midway, below the least");
    // Both nearest seams lie past it, on either side: no place keeps both a cell.
    const View crossed =
        docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
               {"top", "x", 0.5f, {"left.split", "side.split"}},
               {"left", "x", 0.3f, {"inner.split", "pair.split"}},
               {"inner", "x", 0.4f, {"tree-panel.bar", "files-panel.bar"}},
               {"pair", "x", 0.2f, {"editor-panel.bar", "output-panel.bar"}},
               {"side", "y", 0.325f, {"graph-panel.bar", "notes-panel.bar"}}});
    drag(crossed, "left", 0.9f, "both sides crossed, right");
    drag(crossed, "left", 0.1f, "both sides crossed, left");
    // The files' seam at 0.4 lies past it, the editor's at 0.38 not, but past the files':
    // the nested seams crossed each other, so each bound is a cell from its own.
    const View one_crossed =
        docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
               {"top", "x", 0.5f, {"left.split", "side.split"}},
               {"left", "x", 0.3f, {"inner.split", "pair.split"}},
               {"inner", "x", 0.4f, {"tree-panel.bar", "files-panel.bar"}},
               {"pair", "x", 0.38f, {"editor-panel.bar", "output-panel.bar"}},
               {"side", "y", 0.325f, {"graph-panel.bar", "notes-panel.bar"}}});
    drag(one_crossed, "left", 0.9f, "the nested seams crossed, one side, right");
    drag(one_crossed, "left", 0.1f, "the nested seams crossed, one side, left");
    constexpr VP_VIEW::Rect seam_wide{
        .offset = {0, 24}, .extent = {static_cast<std::uint32_t>(seam_width), 696}};
    rows.row(std::format("top to 0.01 in a whole a seam wide -> {}",
                         kept_beside(desk(),
                                     "ide.desks.cli.top.split",
                                     seam_wide,
                                     seam_wide,
                                     {.along = 0, .ratio = 0.5f},
                                     0.01f,
                                     desk_cell[0],
                                     cut_of)));
  });

  // The room a desk's nodes need for each panel to show a cell: a split's halves along
  // its axis with its seam, the larger across it, a hidden half none.
  bench.check("Halves.h/needs_of", [](Rows &rows) {
    for (const auto &[view, what] :
         std::vector<std::pair<View, std::string>>{{desk(), "as laid"},
                                                   {desk(0.65f, 1.0f), "the side hidden"},
                                                   {busy(), "busy"}})
      for (const char *split : {"dock", "top", "left"})
        rows.row(std::format("{}, {}: {}",
                             what,
                             split,
                             show(needs_of(view,
                                           std::format("ide.desks.cli.{}.split", split),
                                           desk_cell,
                                           cut_of),
                                  rows.names())));
  });

  // The ratios a show, a restore or a move leaves a desk, each panel a cell where the
  // room allows, each seam moved no further than that needs; every split moving, but
  // where a row names those a shown panel's way passes, and below a seam that moved,
  // as a row names those its line moved, the splits along its axis too.
  bench.check("Halves.h/fit_seams", [](Rows &rows) {
    const auto fit = [&](const View &view,
                         const VP_VIEW::Rect &room,
                         std::string_view what,
                         std::optional<std::vector<std::string>> reach = std::nullopt,
                         std::vector<std::string> moved = {}) {
      std::vector<std::string> moving;
      for (const Node &each : view.nodes)
        if (each.name.ends_with(".split"))
          moving.push_back(each.name);
      const auto named = [](std::vector<std::string> splits) {
        for (std::string &split : splits)
          split = std::format("ide.desks.cli.{}.split", split);
        return splits;
      };
      const std::vector<std::string> reached = reach ? named(*reach) : moving;
      const std::vector<std::string> line = named(moved);
      std::vector<std::pair<std::string, float>> fitted;
      fit_seams(view,
                std::string(desk_root),
                room,
                room,
                desk_cell,
                cut_of,
                reached,
                line,
                fitted);
      std::string text;
      for (const auto &[split, ratio] : fitted)
        text.append(text.empty() ? "" : ", ").append(std::format("{} {}", split, ratio));
      rows.row(std::format(
          "{}: [{}] {}", what, text, panels(with(view, fitted), rows.names(), room)));
    };
    fit(desk(), desk_room, "as laid");
    fit(desk(0.05f), desk_room, "the dock dragged up while the side hid, the side shown");
    fit(desk(0.65f, 0.5f, 0.6f), desk_room, "the tree's seam past the editor's");
    fit(desk(0.65f, 0.5f, 0.125f, 0.95f), desk_room, "the graph's seam past the dock's");
    fit(desk(0.05f, 1.0f), desk_room, "the side hidden, so no need of its own");
    fit(busy(), desk_room, "busy, as laid");
    fit(docks({{"dock", "x", 0.25f, {"terminal-panel.bar", "top.split"}},
               {"top", "x", 0.5f, {"left.split", "side.split"}},
               {"left", "x", 0.125f, {"tree-panel.bar", "editor-panel.bar"}},
               {"side", "y", 0.325f, {"graph-panel.bar", "output-panel.bar"}}}),
        desk_room,
        "the terminal moved left of the desk, the others not scaled");
    fit(docks({{"dock", "y", 0.05f, {"top.split", "terminal-panel.bar"}},
               {"top", "x", 0.5f, {"left.split", "side.split"}},
               {"left", "x", 0.125f, {"tree-panel.bar", "editor-panel.bar"}},
               {"side", "y", 0.325f, {"graph-panel.bar", "output-panel.bar"}}},
              {"side"}),
        desk_room,
        "the side counting in no whole keeps its ratio");
    // The dock fits the side's two cells to the pixel, where no thousandth lands a cell
    // from both of its edges: graph and output 16 each.
    fit(desk(0.05f),
        {.offset = {0, 24}, .extent = {1280, 690}},
        "the side's room holding its cells to the pixel, shared");
    // Along x in the whole room, the tree and the editor in the last 20 pixels: their
    // two cells and the seam, to the pixel, shared.
    fit(docks({{"dock", "x", 0.984f, {"terminal-panel.bar", "left.split"}},
               {"left", "x", 0.99f, {"tree-panel.bar", "editor-panel.bar"}}}),
        desk_room,
        "two cells to the pixel along x, shared");
    fit(desk(),
        {.offset = {0, 24}, .extent = {30, 40}},
        "a room too small for every cell, each seam left as it is");
    fit(busy(), {.offset = {0, 24}, .extent = {4, 4}}, "a room a seam wide: none moves");
    fit(desk(0.65f, 0.5f, 0.6f),
        desk_room,
        "a hide giving room back reveals none, an empty reach: none moves",
        std::vector<std::string>{});
    // Only the shown panel's own dividers, from the desk down to it, and those below a
    // seam its line or the fit moved, along that seam's axis.
    const std::vector<std::string> graph_way{"dock", "top", "side"};
    const std::vector<std::string> editor_way{"dock", "top", "left"};
    fit(desk(0.65f, 0.5f, 0.6f),
        desk_room,
        "the graph shown, its line giving the top its ratio back: the tree's seam past "
        "the editor's fits below it, the editor a cell",
        graph_way,
        {"top"});
    fit(desk(0.65f, 0.5f, 0.125f, 0.829f),
        desk_room,
        "the terminal shown, its line giving the dock its ratio back: the graph's seam "
        "past it fits below it, the output a cell",
        std::vector<std::string>{"dock"},
        {"dock"});
    fit(desk(0.65f, 0.5f, 0.125f, 0.001f),
        desk_room,
        "the terminal shown, the graph's ratio typed tiny: it stays, as the room left "
        "the graph is as it was",
        std::vector<std::string>{"dock"},
        {"dock"});
    fit(desk(0.65f, 0.5f, 0.125f, 0.95f),
        desk_room,
        "the editor shown, no line moving the dock: the graph's seam past it stays",
        editor_way);
    fit(desk(0.05f),
        desk_room,
        "the dock dragged up, the editor shown: the dock moves, the side fits below it",
        editor_way);
  });

  // A panel shown again gets back the place it had, each seam beyond it that lay inside
  // that place, dragged there while it hid, moving out as far as its own seam, so the
  // panels between keep their size and the one beyond gives the room back: the desk
  // before the show, then as the show's lines left it, the place wanted.
  bench.check("Halves.h/push_room", [](Rows &rows) {
    const auto push = [&](const View &before,
                          const View &shown,
                          std::string_view panel,
                          std::array<std::pair<float, float>, 2> wanted,
                          std::string_view what,
                          const VP_VIEW::Rect &room = desk_room) {
      Spots spots;
      spots_in(before, desk_root, whole_place, cut_of, spots);
      View view = shown;
      std::vector<std::pair<std::string, float>> pushed;
      push_room(view,
                std::format("ide.desks.cli.{}-panel.bar", panel),
                wanted,
                spots,
                room,
                desk_cell,
                cut_of,
                write_ratio,
                pushed);
      // Then the fit the docking part sends after it: the panel's way and each seam
      // pushed, and below each seam that moved.
      const std::string bar = std::format("ide.desks.cli.{}-panel.bar", panel);
      std::vector<std::string> reach;
      for (const auto &[split, half] : way_to(view, bar))
        reach.push_back(split);
      for (const auto &[split, ratio] : pushed)
        reach.push_back(split);
      const std::vector<std::string> moved = moved_since(view, desk_root, spots, cut_of);
      std::vector<std::pair<std::string, float>> fitted;
      fit_seams(view,
                std::string(desk_root),
                room,
                room,
                desk_cell,
                cut_of,
                reach,
                moved,
                fitted);
      const auto listed = [](const std::vector<std::pair<std::string, float>> &ratios) {
        std::string text;
        for (const auto &[split, ratio] : ratios)
          text.append(text.empty() ? "" : ", ")
              .append(std::format("{} {}", split, ratio));
        return text;
      };
      rows.row(std::format("{}: pushed [{}], fitted [{}] {}",
                           what,
                           listed(pushed),
                           listed(fitted),
                           panels(with(view, fitted), rows.names(), room)));
    };
    const std::pair<float, float> all{0.0f, 1.0f};
    push(desk(1.0f, 0.5f, 0.125f, 0.9f),
         desk(0.65f, 0.5f, 0.125f, 0.9f),
         "terminal",
         {all, {0.65f, 1.0f}},
         "the terminal hid, the graph's seam dragged to 0.9: the output keeps its size, "
         "the graph gives");
    push(desk(0.2f, 0.5f, 0.125f, 0.0f),
         desk(0.2f, 0.5f, 0.125f, 0.325f),
         "graph",
         {{{0.5f, 1.0f}, {0.0f, 0.325f}}},
         "the graph hid, the dock dragged up to 0.2: the output keeps its size, the "
         "terminal gives");
    push(desk(0.65f, 1.0f, 0.704f, 0.0f),
         desk(0.65f, 0.5f, 0.704f, 1.0f),
         "graph",
         {{{0.5f, 1.0f}, {0.0f, 0.325f}}},
         "graph and output hid, the tree's seam dragged to 0.704: the editor and the "
         "tree halve what is left");
    const auto copied = [](float left, float copy) {
      return docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
                    {"top", "x", 0.5f, {"left.split", "side.split"}},
                    {"left", "x", left, {"tree-panel.bar", "pair.split"}},
                    {"pair", "x", copy, {"editor-panel.bar", "copy-panel.bar"}},
                    {"side", "y", 0.325f, {"graph-panel.bar", "output-panel.bar"}}});
    };
    push(copied(0.0f, 0.05f),
         copied(0.125f, 0.05f),
         "tree",
         {{{0.0f, 0.125f}, {0.0f, 0.65f}}},
         "the tree hid, the editor's seam with its copy dragged to 0.05: the editor "
         "keeps its size, the copy gives");
    push(desk(0.65f, 0.049f, 0.0f),
         desk(0.65f, 0.049f, 0.125f),
         "tree",
         {{{0.0f, 0.125f}, {0.0f, 0.65f}}},
         "the tree hid, the side's seam dragged to 0.049: the editor keeps its size, the "
         "side gives");
    push(desk(1.0f, 0.5f, 0.125f, 0.6f),
         desk(0.65f, 0.5f, 0.125f, 0.6f),
         "terminal",
         {all, {0.65f, 1.0f}},
         "the graph's seam dragged to 0.6, outside the terminal's place: it stays");
    push(desk(1.0f, 0.5f, 0.125f, 0.65f),
         desk(0.65f, 0.5f, 0.125f, 0.65f),
         "terminal",
         {all, {0.65f, 1.0f}},
         "the graph's seam dragged to 0.65, where the terminal's place starts: the "
         "output, "
         "all in the way, keeps its size, to half of what is left");
    const auto stacked = [](float side, float notes) {
      return docks({{"dock", "y", 0.2f, {"top.split", "terminal-panel.bar"}},
                    {"top", "x", 0.5f, {"left.split", "side.split"}},
                    {"left", "x", 0.125f, {"tree-panel.bar", "editor-panel.bar"}},
                    {"side", "y", side, {"graph-panel.bar", "rest.split"}},
                    {"rest", "y", notes, {"output-panel.bar", "notes-panel.bar"}}});
    };
    push(stacked(0.0f, 0.1f),
         stacked(0.325f, 0.1f),
         "graph",
         {{{0.5f, 1.0f}, {0.0f, 0.325f}}},
         "two panels in the way, a seam between them: both keep their size");
    const auto nested = [](float side, float notes) {
      return docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
                    {"top", "x", 0.5f, {"left.split", "side.split"}},
                    {"left", "x", 0.125f, {"tree-panel.bar", "editor-panel.bar"}},
                    {"side", "y", side, {"pair.split", "output-panel.bar"}},
                    {"pair", "y", notes, {"graph-panel.bar", "notes-panel.bar"}}});
    };
    push(nested(1.0f, 0.5f),
         nested(0.325f, 0.5f),
         "output",
         {{{0.5f, 1.0f}, {0.325f, 0.65f}}},
         "the output hid, the notes' seam above it dragged to 0.5, the output's own seam "
         "ending at the dock's: the notes keep their size, the graph gives");
    // A bound on the panel's high side, nested: its place starts at a parent's seam,
    // where the panel hid, not at the room's end, so the push adds no seam's share.
    const auto beside_editor = [](float pair, float rest) {
      return docks({{"dock", "y", 0.65f, {"top.split", "terminal-panel.bar"}},
                    {"top", "x", 0.5f, {"left.split", "side.split"}},
                    {"left", "x", 0.125f, {"tree-panel.bar", "pair.split"}},
                    {"pair", "x", pair, {"editor-panel.bar", "rest.split"}},
                    {"rest", "x", rest, {"copy-panel.bar", "notes-panel.bar"}},
                    {"side", "y", 0.325f, {"graph-panel.bar", "output-panel.bar"}}});
    };
    push(beside_editor(0.0f, 0.2f),
         beside_editor(0.3f, 0.2f),
         "editor",
         {{{0.125f, 0.3f}, {0.0f, 0.65f}}},
         "the editor hid, the copy's seam dragged to 0.2, the editor's own seam starting "
         "at the tree's: the copy keeps its size, the notes give");
    push(desk(1.0f, 1.0f, 0.0f, 0.325f),
         desk(0.041f, 0.5f, 0.125f, 0.325f),
         "terminal",
         {all, {0.041f, 1.0f}},
         "a maximize given back, the graph's seam in the column it hid: it took no room, "
         "so it stays");
    push(desk(1.0f, 0.5f, 0.125f, 0.9f),
         desk(0.65f, 0.5f, 0.125f, 0.9f),
         "terminal",
         {all, {0.65f, 1.0f}},
         "the room too small: the push stops where a drag would, the fit then gives the "
         "graph and the output a cell each",
         {.offset = {0, 24}, .extent = {1280, 60}});
    push(desk(1.0f, 0.5f, 0.125f, 0.7f),
         desk(0.3f, 0.5f, 0.125f, 0.7f),
         "terminal",
         {all, {0.3f, 1.0f}},
         "the terminal's place reaching past the graph's seam: the graph, which took it, "
         "and the output in the way halve what is left");
    const auto beside = [](float dock, float pair) {
      return docks({{"dock", "x", dock, {"editor-panel.bar", "pair.split"}},
                    {"pair", "x", pair, {"terminal-panel.bar", "copy-panel.bar"}}});
    };
    push(beside(0.0f, 0.455f),
         beside(0.5f, 0.455f),
         "editor",
         {{{0.0f, 0.5f}, all}},
         "a file opened, the editor hid, two terminals sharing the desk: they halve what "
         "is left");
    const auto three = [](float dock, float pair, float rest) {
      return docks({{"dock", "x", dock, {"editor-panel.bar", "pair.split"}},
                    {"pair", "x", pair, {"terminal-panel.bar", "rest.split"}},
                    {"rest", "x", rest, {"copy-panel.bar", "notes-panel.bar"}}});
    };
    push(three(0.0f, 0.2f, 0.4f),
         three(0.5f, 0.2f, 0.4f),
         "editor",
         {{{0.0f, 0.5f}, all}},
         "the editor hid, two panels in the way and a third giving: the two shrink "
         "alike to half of what is left");
  });

  // A panel dropped at the desk's bottom, a quarter of it, over the terminal: the
  // terminal, left a twentieth of the desk, moves past it at its size once a sliver is
  // more than that, and gives what the panel covers while it is less.
  bench.check("Halves.h/push_side", [](Rows &rows) {
    const auto dropped = [](float drop) {
      return docks({{"drop", "y", drop, {"dock.split", "notes-panel.bar"}},
                    {"dock", "y", 0.7f, {"top.split", "terminal-panel.bar"}},
                    {"top", "x", 0.5f, {"editor-panel.bar", "graph-panel.bar"}}});
    };
    const std::string root = "ide.desks.cli.drop.split";
    Spots spots;
    spots_in(dropped(1.0f), root, whole_place, cut_of, spots);
    for (const float sliver : {1.0f / 16, 0.01f}) {
      View view = dropped(0.75f);
      std::vector<std::pair<std::string, float>> pushed;
      push_side(view,
                "ide.desks.cli.notes-panel.bar",
                {1, 0},
                0.75f,
                spots,
                desk_room,
                desk_cell,
                {cut_of, write_ratio},
                pushed,
                nullptr,
                sliver);
      std::string text;
      for (const auto &[split, ratio] : pushed)
        text += std::format(" {} {}", split, ratio);
      rows.row(std::format("a sliver of {}: pushed [{}]", sliver, text));
    }
  });

  bench.sweep("Halves.h/ratio_at", ratio_at, domain::Type{}, domain::Axis{});
  // A drag holds a seam, so the ratio it starts from is between 0 and 1, and the
  // pointer is somewhere; a seam's middle never reaches the area's ends, so a drag
  // there gives 0 or 1, which hides a half.
  bench.holds(
      "Halves.h/ratio_at",
      "a share from 0 to 1, in thousandths, that puts the seam's middle at the point",
      [](const VP_VIEW::Rect &area, glm::length_t along, float ratio, float at) {
        const std::uint32_t whole = area.extent[along];
        constexpr auto seam = static_cast<std::uint32_t>(seam_width);
        if (ratio <= 0.0f || ratio >= 1.0f || !std::isfinite(at) || whole < 2 * seam ||
            whole > (1U << 20))
          return true;
        const float made = ratio_at(area, along, ratio, at);
        const float room = static_cast<float>(whole - seam);
        const float low = static_cast<float>(area.offset[along]) + seam_width / 2.0f;
        const float high = low + room;
        const float slack = room / 1000.0f + 1.0f;
        if (made == 0.0f || made == 1.0f)
          return at <= low + slack || at >= high - slack;
        if (!(made > 0.0f && made < 1.0f) ||
            std::abs(made * 1000.0f - std::round(made * 1000.0f)) > 1e-3f)
          return false;
        const ::Halves split = halves(area, along, made);
        const float middle =
            static_cast<float>(split.seam.offset[along]) + seam_width / 2.0f;
        return std::abs(middle - std::clamp(at, low, high)) <= slack;
      },
      domain::Type{},
      domain::Axis{},
      domain::Share{},
      domain::Type{});

  bench.sweep("Halves.h/bar_length", bar_length);
  bench.holds("Halves.h/bar_length",
              "never longer than the whole, none for no rows",
              [](std::uint32_t rows, std::uint32_t cell, std::uint32_t whole) {
                const std::uint32_t length = bar_length(rows, cell, whole);
                return length <= whole && (rows != 0 || length == 0);
              });
  bench.holds("Halves.h/bar_length",
              "more rows never a shorter bar",
              [](std::uint32_t rows, std::uint32_t cell, std::uint32_t whole) {
                return rows == std::numeric_limits<std::uint32_t>::max() ||
                       bar_length(rows + 1, cell, whole) >= bar_length(rows, cell, whole);
              });

  // As the bar part takes its size: whole text cells, or a share of one under 1.
  bench.sweep("Halves.h/bar_cut",
              bar_cut,
              domain::Type{},
              domain::Axis{},
              domain::Type{},
              domain::BarSize{},
              domain::Type{},
              domain::Type{});
  bench.holds(
      "Halves.h/bar_cut",
      "the strip and the rest lie in the area, and with a gap no wider than asked fill "
      "it",
      [](const VP_VIEW::Rect &area,
         glm::length_t along,
         bool at_end,
         float size,
         std::uint32_t gap,
         std::uint32_t cell) {
        const BarCut cut = bar_cut(area, along, at_end, size, gap, cell);
        const std::uint64_t filled =
            std::uint64_t{cut.strip.extent[along]} + cut.rest.extent[along];
        const std::uint64_t whole = area.extent[along];
        return filled <= whole && whole - filled <= gap &&
               (whole == filled + gap || cut.rest.extent[along] == 0);
      },
      domain::Type{},
      domain::Axis{},
      domain::Type{},
      domain::BarSize{},
      domain::Type{},
      domain::Type{});

  // A drag's ratio as the split and docking parts keep it, each side a cell of text.
  bench.sweep("Halves.h/kept_open", kept_open, domain::Share{});
  bench.holds(
      "Halves.h/kept_open",
      "the ends a drag stops at, in any length to 2,000 pixels, read back from the "
      "param's three decimals as they are",
      [](std::uint32_t cell) {
        for (std::uint32_t whole = 1; whole <= 2000; ++whole)
          for (const float end : {0.0f, 1.0f}) {
            const float kept = kept_open(end, whole, cell);
            if (number_in<float>(std::format("{:.3f}", kept)) != kept)
              return false;
          }
        return true;
      });
}

} // namespace VP::bench
