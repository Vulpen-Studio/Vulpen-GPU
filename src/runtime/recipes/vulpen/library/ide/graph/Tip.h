#pragma once

#include "contracts/Item.h"
#include "contracts/Rect.h"
#include "contracts/Relation.h"
#include "Boxes.h"
#include "Drawing.h"
#include "Heat.h"
#include "Hover.h"
#include "Layout.h"
#include "Level.h"
#include "Stateless.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int2.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the tip beside the pointer.
namespace {

// "The entrance of thy words giveth light; it giveth understanding unto the simple."
// Psalm 119:130

// What the tip reads of the pointer beside the scene.
struct Pointing {
  glm::vec2 at{};
  glm::ivec2 cell{};     // of the font the tip shows in
  bool control = false;  // held, so a drag or the wheel moves a box's image
  bool dragging = false; // anything: a box, the ground or a select box
};

// Writes into an empty tip what lies under the pointer, and returns where it shows, of no
// extent for none. With control over a box's image that is what control does there; else
// a box's rows past listed_room, or what scrolls a file's lines there; its name or row
// the box cuts short, whole; or what it costs, and what the view says of its node; else
// the rows of the curve there, or a row each of the curves when several share the place,
// as a lane's do.
VP_VIEW::Rect write_tip(VP_VIEW::Items &tip,
                        const Scene &scene,
                        std::span<const VP_VIEW::Relation> relations,
                        const Pointing &pointing) {
  const Level &level = scene.level;
  const std::size_t at = scene.hovered.corner ? no_box : scene.hovered.box;
  // A drag shows no row of the box it goes over.
  const std::size_t rested = pointing.dragging ? no_box : at;
  const std::size_t row =
      rested == no_box ? title_row : scene.sight.row_under(rested, pointing.at);
  const auto cells = [](std::uint32_t extent, std::int32_t cell, std::int32_t margin) {
    return static_cast<std::int32_t>(extent) / cell - margin;
  };
  const auto width = [&] {
    return static_cast<std::size_t>(
        std::max(cells(scene.area.extent.x, pointing.cell.x, tip_margin), 1));
  };
  std::string whole;
  if (const std::size_t seen =
          pointing.control ? scene.sight.image_under(pointing.at) : no_box;
      seen != no_box) {
    const std::string &image = *scene.panes.image_in(level.box(seen));
    tip.push_back({.label = told_look(image, scene.panes.seen(image).zoom)});
  } else if (rested != no_box && row == more_row && level.box(rested).lines)
    tip.push_back({.label = std::string(told_lines)});
  else if (scene.sight.toggle_under(pointing.at) != no_box)
    tip.push_back({.label = std::string(interact_param)});
  else if (rested != no_box && row == more_row && pointing.cell.x > 0) {
    const Placed &placed = level.placed(rested);
    tell_more(tip,
              level.rows(rested).subspan(placed.list_from + placed.listed, placed.more),
              width());
  } else if (rested != no_box &&
             !(whole = cut_short(
                   level.boxes(), level.placed(rested), rested, row, level.cell()))
                  .empty())
    tip.push_back({.label = std::move(whole)});
  else if (at != no_box) {
    if (at < scene.heating.weights.size() && pointing.cell.x > 0 &&
        (told(scene.heating.weights[at]) || scene.heating.asks(at))) {
      tell_cost(tip, level.box(at).title, scene.heating.weights[at], width());
      tell_steps(tip, scene.heating, level.boxes(), at, width());
      tell_table(tip, scene.heating, at, level.box(at).title, width());
    }
    if (rested != no_box && level.box(at).role)
      tell_node(tip, level.boxes(), level.box(at));
  } else if (scene.near.size() == 1)
    tell(tip, level.boxes(), scene.near.front().second, relations, level.base());
  else
    for (const auto &[near, end] : scene.near)
      if (std::string joined = joins(level.boxes(), end); !joined.empty())
        tip.push_back({.label = std::move(joined)});
  if (tip.empty() || pointing.cell.y <= 0)
    return {};
  cut_tip(tip,
          static_cast<std::size_t>(
              std::max(cells(scene.area.extent.y, pointing.cell.y, 2), 0)));
  return tip_place(tip, pointing.cell, pointing.at, scene.area);
}

} // namespace
