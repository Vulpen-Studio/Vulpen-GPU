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

namespace {

using worlds::connection;
using worlds::node;

constexpr VP_VIEW::Rect desk_room{.offset = {0, 24}, .extent = {1280, 696}};
constexpr glm::uvec2 desk_cell{8, 16};

// A desk as docks.log lays it out, a split's axis and ratio its own as the view runs it,
// and the panels' bars; with the ratios given in place of its own.
View desk(float dock = 0.65f,
          float top = 0.5f,
          float left = 0.125f,
          float side = 0.325f) {
  View made{.name = "ide"};
  const auto split = [&](std::string name, std::string axis, float ratio) {
    made.nodes.push_back(
        node(std::format("ide.desks.cli.{}.split", name),
             {{"axis", std::move(axis)}, {"ratio", std::format("{}", ratio)}}));
  };
  split("dock", "y", dock);
  split("top", "x", top);
  split("left", "x", left);
  split("side", "y", side);
  for (const char *panel : {"tree", "editor", "graph", "output", "terminal"})
    made.nodes.push_back(
        node(std::format("ide.desks.cli.{}-panel.bar", panel), {{"size", "1"}}));
  for (const auto &[from, to] : std::vector<std::pair<std::string, std::string>>{
           {"dock.split.first", "top.split"},
           {"dock.split.second", "terminal-panel.bar"},
           {"top.split.first", "left.split"},
           {"top.split.second", "side.split"},
           {"left.split.first", "tree-panel.bar"},
           {"left.split.second", "editor-panel.bar"},
           {"side.split.first", "graph-panel.bar"},
           {"side.split.second", "output-panel.bar"}})
    made.connections.push_back(connection(from,
                                          std::format("ide.desks.cli.{}", from),
                                          {std::format("ide.desks.cli.{}.area", to)}));
  return made;
}

// Each panel's Rect in a desk, as its splits lay it out in the room.
std::string panels(const View &view, Names &names) {
  const auto ratio = [&](std::string_view split) {
    return cut_of(view, std::format("ide.desks.cli.{}.split", split))->ratio;
  };
  const ::Halves dock = halves(desk_room, desk_room, 1, ratio("dock"));
  const ::Halves top = halves(dock.first, desk_room, 0, ratio("top"));
  const ::Halves left = halves(top.first, desk_room, 0, ratio("left"));
  const ::Halves side = halves(top.second, desk_room, 1, ratio("side"));
  return std::format("tree {}, editor {}, graph {}, output {}, terminal {}",
                     show(left.first, names),
                     show(left.second, names),
                     show(side.first, names),
                     show(side.second, names),
                     show(dock.second, names));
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
  // the other axis, and none in a half a ratio of 0 or 1 hides.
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
  });

  // Each seam dragged to a ratio, kept so the panels beside it keep a cell as far as the
  // nearest seam inside each half, or its area's edge; every other seam stays.
  bench.check("Halves.h/kept_beside", [](Rows &rows) {
    const auto drag = [&](const View &view,
                          std::string_view split,
                          float to,
                          std::string_view what) {
      const float dock = cut_of(view, "ide.desks.cli.dock.split")->ratio;
      const float top = cut_of(view, "ide.desks.cli.top.split")->ratio;
      const ::Halves docked = halves(desk_room, desk_room, 1, dock);
      const VP_VIEW::Rect area = split == "dock"  ? desk_room
                                 : split == "top" ? docked.first
                                 : split == "left"
                                     ? halves(docked.first, desk_room, 0, top).first
                                     : halves(docked.first, desk_room, 0, top).second;
      const glm::length_t along = split == "dock" || split == "side" ? 1 : 0;
      const float kept = kept_beside(view,
                                     std::format("ide.desks.cli.{}.split", split),
                                     area,
                                     desk_room,
                                     along,
                                     to,
                                     desk_cell[along],
                                     cut_of);
      rows.row(std::format(
          "{} to {}, {} -> {}: {}",
          split,
          to,
          what,
          kept,
          panels(desk(split == "dock" ? kept : dock,
                      split == "top" ? kept : top,
                      split == "left" ? kept
                                      : cut_of(view, "ide.desks.cli.left.split")->ratio,
                      split == "side" ? kept
                                      : cut_of(view, "ide.desks.cli.side.split")->ratio),
                 rows.names())));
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
    drag(desk(0.65f, 0.5f, 0.125f, 0.95f), "dock", 0.5f, "no room for two cells");
    constexpr VP_VIEW::Rect seam_wide{
        .offset = {0, 24}, .extent = {static_cast<std::uint32_t>(seam_width), 696}};
    rows.row(std::format("top to 0.01 in a whole a seam wide -> {}",
                         kept_beside(desk(),
                                     "ide.desks.cli.top.split",
                                     seam_wide,
                                     seam_wide,
                                     0,
                                     0.01f,
                                     desk_cell[0],
                                     cut_of)));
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
}

} // namespace VP::bench
