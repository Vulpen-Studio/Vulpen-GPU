#pragma once

#include "contracts/Item.h"
#include "contracts/Rect.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int2.hpp>
#include <glm/ext/vector_uint2.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>

// The tip a part hands a tooltip as the pointer rests on what it shows, as the graph's
// boxes and the editor's margin do: how many rows it holds, and where they show.
namespace {

// "But sanctify the Lord God in your hearts: and be ready always to give an answer to
// every man that asketh you a reason of the hope that is in you with meekness and fear:"
// 1 Peter 3:15

// The rows a tip shows, at most, the last then saying how many more there are.
constexpr std::size_t tip_rows = 16;

// A tip's rows past room go, the last row saying how many there were: tip_rows at most,
// or as many as the area holds with a cell above and below them, two at least. It says
// rows, as after a row that lists names "and 9 more" read as nine names more.
inline void cut_tip(VP_VIEW::Items &tip, std::size_t room) {
  room = std::max<std::size_t>(std::min(room, tip_rows), 2);
  if (tip.size() <= room)
    return;
  const std::size_t more = tip.size() - room + 1;
  tip.resize(room - 1);
  tip.push_back({.label = std::format("and {} rows more", more)});
}

// Where a tip shows, its rows in cells of the font's own size: beside the pointer, below
// it and to its right, or where that leaves the area, above it or to its left, kept a
// cell inside the area, and as wide as its widest row, or the area, which cuts the rows
// past it.
inline VP_VIEW::Rect tip_place(std::span<const VP_VIEW::Item> tip,
                               glm::ivec2 cell,
                               glm::vec2 pointer,
                               const VP_VIEW::Rect &area) {
  std::size_t widest = 0;
  for (const VP_VIEW::Item &row : tip)
    widest = std::max(widest, row.label.size());
  const glm::ivec2 at_pointer(glm::round(pointer));
  const glm::ivec2 low = area.offset + cell;
  const glm::ivec2 high = area.offset + glm::ivec2(area.extent) - cell;
  const glm::ivec2 size(
      std::min(static_cast<std::int32_t>(widest) * cell.x, std::max(high.x - low.x, 0)),
      static_cast<std::int32_t>(tip.size()) * cell.y);
  glm::ivec2 at = at_pointer + glm::ivec2(2 * cell.x, cell.y);
  if (at.x + size.x > high.x)
    at.x = at_pointer.x - 2 * cell.x - size.x;
  if (at.y + size.y > high.y)
    at.y = at_pointer.y - cell.y - size.y;
  return {.offset = glm::max(at, low), .extent = glm::uvec2(size)};
}

} // namespace
