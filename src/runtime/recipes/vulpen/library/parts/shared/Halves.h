#pragma once

#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Connections.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "And, behold, the veil of the temple was rent in twain from the top to the bottom; and
// the earth did quake, and the rocks rent;" Matthew 27:51

// How a dock lays out, so the split and the bar parts lay it out, and the docking part
// finds where each panel and its tab strip show, alike (RV09), a seam dragged too: a
// split divides a Rect in two along an axis, the first taking its ratio of the room the
// seam between them leaves, or, given a whole, as a desk's room, the seam starting at
// that ratio of the whole's room and the halves kept to the Rect (F-366); a ratio of 0 or
// 1 gives one half the whole and the other none, with no seam, as a panel hidden; and a
// bar cuts rows of text off a Rect's edge, a pad either side of them.
constexpr std::int32_t seam_width = 4; // in pixels: the gap a press on a split grabs
constexpr std::uint32_t bar_pad = 4;   // in pixels, either side of a bar's text cells
// A ratio keeps the three decimals param set writes, while dragged too, so letting go
// moves nothing.
constexpr float ratio_steps = 1000.0f;
// Where a split and a bar take the Rect they lay out, and the Rects a split hands its two
// halves, in the order the ratio counts them. A split in a desk takes the desk's room at
// its whole, so every seam there is a share of one Rect (F-366).
constexpr std::string_view area_port = "area";
constexpr std::array<std::string_view, 2> half_ports{"first", "second"};
constexpr std::string_view whole_port = "whole";

struct Halves {
  VP_VIEW::Rect first;
  VP_VIEW::Rect seam;
  VP_VIEW::Rect second;
};

// The area from start along the axis, length long, and whole across it. Added in 64
// bits, as a start past what an offset holds would wrap the part to the area's other
// side: it stops at the offset's end.
inline VP_VIEW::Rect part_of(const VP_VIEW::Rect &area,
                             glm::length_t along,
                             std::int32_t start,
                             std::int32_t length) {
  using Offset = std::numeric_limits<std::int32_t>;
  VP_VIEW::Rect rect = area;
  rect.offset[along] =
      static_cast<std::int32_t>(std::clamp(std::int64_t{area.offset[along]} + start,
                                           std::int64_t{Offset::min()},
                                           std::int64_t{Offset::max()}));
  rect.extent[along] = static_cast<std::uint32_t>(length);
  return rect;
}

// Where along the axis a seam starts at a ratio of a whole, before its split keeps it to
// its area: a ratio of 0 or 1 cuts no seam, so its room is the whole's, from end to end.
// In 64 bits, a ratio past 0 to 1 taken as its end, so no whole or ratio wraps, on a
// 32-bit long too (F-366).
inline std::int64_t
seam_at(const VP_VIEW::Rect &whole, glm::length_t along, float ratio) {
  const std::int64_t wide = whole.extent[along];
  const bool cut = ratio > 0.0f && ratio < 1.0f;
  const std::int64_t room = wide - (cut ? std::min<std::int64_t>(seam_width, wide) : 0);
  const float share = std::isnan(ratio) ? 0.0f : std::clamp(ratio, 0.0f, 1.0f);
  const std::int64_t start = whole.offset[along];
  return share >= 1.0f ? start + room
                       : start + std::llround(static_cast<float>(room) * share);
}

// Where a seam starting at a point along the axis is, in the thousandths of a whole's
// room a ratio counts: the inverse of seam_at, for a whole with room past its seam.
inline float
steps_at(const VP_VIEW::Rect &whole, glm::length_t along, std::int64_t start) {
  const std::int64_t wide = whole.extent[along];
  const std::int64_t room = wide - std::min<std::int64_t>(seam_width, wide);
  return static_cast<float>(start - whole.offset[along]) / static_cast<float>(room) *
         ratio_steps;
}

// The least and the most ratio of a whole whose seam leaves at least before pixels from
// low to its start and after pixels from its end to high, rounded inward to the steps a
// ratio keeps; the least past the most where both do not fit.
inline std::pair<float, float> ratios_between(const VP_VIEW::Rect &whole,
                                              glm::length_t along,
                                              std::pair<std::int64_t, std::int64_t> span,
                                              std::int64_t before,
                                              std::int64_t after) {
  const std::int64_t seam = std::min<std::int64_t>(seam_width, whole.extent[along]);
  return {std::ceil(steps_at(whole, along, span.first + before)) / ratio_steps,
          std::floor(steps_at(whole, along, span.second - after - seam)) / ratio_steps};
}

// Along the axis, 0 for x and 1 for y; the seam as wide as the area allows. The ratio is
// of the whole's room, so the seam stays where it is as another seam moves, while the
// halves keep to the area: a seam the whole puts past it leaves a half none. The whole
// of a split outside a desk is its area.
inline Halves halves(const VP_VIEW::Rect &area,
                     const VP_VIEW::Rect &whole,
                     glm::length_t along,
                     float ratio) {
  const auto length = static_cast<std::int32_t>(area.extent[along]);
  const std::int32_t seam =
      ratio > 0.0f && ratio < 1.0f ? std::min(seam_width, length) : 0;
  const std::int32_t room = length - seam;
  const std::int64_t at = seam_at(whole, along, ratio) - area.offset[along];
  const auto first =
      static_cast<std::int32_t>(room >= 0 ? std::clamp<std::int64_t>(at, 0, room) : at);
  return {.first = part_of(area, along, 0, first),
          .seam = part_of(area, along, first, seam),
          .second = part_of(area, along, first + seam, room - first)};
}

inline Halves halves(const VP_VIEW::Rect &area, glm::length_t along, float ratio) {
  return halves(area, area, along, ratio);
}

// The ratio of a Rect, the whole a split counts in, that puts the seam's middle at a
// point along the axis, as a drag moves it from the ratio it has; that ratio while the
// halves have no room.
inline float
ratio_at(const VP_VIEW::Rect &whole, glm::length_t along, float ratio, float at) {
  const Halves split = halves(whole, along, ratio);
  const auto room =
      static_cast<std::int32_t>(split.first.extent[along] + split.second.extent[along]);
  if (room == 0)
    return ratio;
  const float first = at - static_cast<float>(whole.offset[along]) -
                      static_cast<float>(seam_width) / 2.0f;
  const float share = std::clamp(first / static_cast<float>(room), 0.0f, 1.0f);
  return std::round(share * ratio_steps) / ratio_steps;
}

// The ratio a drag gives a split whole long along its axis, each half keeping at least
// a cell of text, cell long, of the room its seam leaves, as halves divides it, so a
// drag never hides a half, as a panel's close mark does, and its seam stays to drag
// back; where two cells do not fit, the least share that keeps the seam. The split part
// keeps its ratio so, and the docking part the panels it seats as it goes, alike, so
// what a drag shows is what its let-go sets.
inline float kept_open(float ratio, std::uint32_t whole, std::uint32_t cell) {
  const auto length = static_cast<std::int64_t>(whole);
  const std::int64_t room = length - std::min<std::int64_t>(seam_width, length);
  if (room <= 0)
    return ratio;
  const float step = 1.0f / ratio_steps;
  const float least = std::max(
      step,
      std::ceil(static_cast<float>(cell) / static_cast<float>(room) * ratio_steps) /
          ratio_steps);
  return least > 0.5f ? std::clamp(ratio, step, 1.0f - step)
                      : std::clamp(ratio, least, 1.0f - least);
}

// How a split cuts, as a view holds it: along x, 0, or y, 1, at its ratio.
struct Cut {
  glm::length_t along = 0;
  float ratio = 0.0f;
};

// What reads a node's cut from a view, as the part handing it reads views; none for a
// node that is no split.
using CutReader = std::optional<Cut> (*)(const VP::View &, std::string_view);

// A split as the view runs it, each recipe a node uses unfolded: its own axis and ratio;
// none for a node lacking either, as a bar.
inline std::optional<Cut> cut_of(const VP::View &view, std::string_view node) {
  const auto found = std::ranges::find(view.nodes, node, &VP::Node::name);
  const VP::Param *const axis =
      found == view.nodes.end() ? nullptr : found->param("axis");
  const VP::Param *const ratio = axis ? found->param("ratio") : nullptr;
  if (!ratio)
    return std::nullopt;
  Cut cut{.along = axis->value == "y" ? 1 : 0};
  std::from_chars(
      ratio->value.data(), ratio->value.data() + ratio->value.size(), cut.ratio);
  return cut;
}

// The seam along the axis nearest a split's own inside one half, as a ratio of the
// whole every split there shares: the largest in the first half, the least in the
// second; none for none. It looks through each split the half seats, of either axis,
// and the halves of it that show, as one at 0 or 1 hides the other's with all it holds;
// a split counting in no whole gives no seam, its ratio no share of it, but the splits
// inside it still do, as fit_seams walks them (F-366). Connections form no cycle; depth
// bounds a view that would.
inline void nearest_in(const VP::View &view,
                       std::string_view split,
                       std::size_t half,
                       glm::length_t along,
                       CutReader read,
                       std::optional<float> &nearest,
                       std::size_t from_half,
                       std::size_t depth = 0) {
  const VP::Connection *const seats = connection_from(view, split, half_ports[half]);
  if (!seats || depth > view.connections.size())
    return;
  for (const VP::Endpoint &to : seats->to) {
    const std::optional<Cut> cut =
        to.port == area_port ? read(view, to.node) : std::nullopt;
    if (!cut)
      continue;
    if (cut->along == along && cut->ratio > 0.0f && cut->ratio < 1.0f &&
        connected(view, to.node, whole_port))
      nearest = !nearest         ? cut->ratio
                : from_half == 0 ? std::max(*nearest, cut->ratio)
                                 : std::min(*nearest, cut->ratio);
    for (std::size_t each = 0; each < half_ports.size(); ++each)
      if (each == 0 ? cut->ratio > 0.0f : cut->ratio < 1.0f)
        nearest_in(view, to.node, each, along, read, nearest, from_half, depth + 1);
  }
}

// The ratio a drag toward a ratio gives a split counting in a whole, its cut the axis and
// the ratio it has: the panels beside its seam each keep at least a cell of text, cell
// long, as far as the nearest seam inside its half, or the area's edge, so the seam
// moves alone and stops before a panel on either side would show less, as kept_open
// keeps a split's own halves. Where two cells do not fit between those neighbours, the
// bound is midway between them; where they crossed each other, each bound is a cell
// from its own neighbour. A seam lying past a bound already, beyond a nested seam or
// within a cell of it, as a seam moved while that one hid leaves it, stays where it is
// until the drag moves it toward room: it never crosses that seam, nor jumps (F-366).
// Never at 0 or 1. The split part keeps its drag so, and the docking part the panels it
// seats, alike.
inline float kept_beside(const VP::View &view,
                         std::string_view split,
                         const VP_VIEW::Rect &area,
                         const VP_VIEW::Rect &whole,
                         Cut cut,
                         float to,
                         std::uint32_t cell,
                         CutReader read) {
  const glm::length_t along = cut.along;
  const std::int64_t wide = whole.extent[along];
  const std::int64_t seam = std::min<std::int64_t>(seam_width, wide);
  if (wide - seam <= 0)
    return to;
  std::array<std::optional<float>, 2> nearest;
  for (std::size_t half = 0; half < nearest.size(); ++half)
    nearest_in(view, split, half, along, read, nearest[half], half);
  const std::int64_t low =
      nearest[0] ? seam_at(whole, along, *nearest[0]) + seam : area.offset[along];
  const std::int64_t high = nearest[1]
                                ? seam_at(whole, along, *nearest[1])
                                : std::int64_t{area.offset[along]} + area.extent[along];
  const std::int64_t keep =
      low > high ? cell : std::clamp<std::int64_t>((high - low - seam) / 2, 0, cell);
  auto [least, most] = ratios_between(whole, along, {low, high}, keep, keep);
  if (least > most && low <= high)
    least = most =
        std::round(steps_at(whole, along, (low + high - seam) / 2)) / ratio_steps;
  const float kept =
      std::clamp(to, std::min(least, cut.ratio), std::max(most, cut.ratio));
  return std::clamp(kept, 1.0f / ratio_steps, 1.0f - 1.0f / ratio_steps);
}

// The least room a node a split's half seats needs along x and y for every panel it holds
// to show a cell of text, cell: a panel's a cell; a split's, along its axis, its halves
// that show and the seam between them, and across it, the larger; nothing for a half
// seating none.
inline glm::uvec2 needs_of(const VP::View &view,
                           std::string_view node,
                           glm::uvec2 cell,
                           CutReader read,
                           std::size_t depth = 0);

// What the nodes a split's half seats need, as needs_of says, the larger of each, as
// they share its Rect; none past a depth no view's connections reach without a cycle.
inline glm::uvec2 needs_in(const VP::View &view,
                           std::string_view split,
                           std::size_t half,
                           glm::uvec2 cell,
                           CutReader read,
                           std::size_t depth = 0) {
  glm::uvec2 least{0, 0};
  if (const VP::Connection *const seats = connection_from(view, split, half_ports[half]);
      seats && depth <= view.connections.size())
    for (const VP::Endpoint &to : seats->to)
      if (to.port == area_port) {
        const glm::uvec2 each = needs_of(view, to.node, cell, read, depth + 1);
        least = {std::max(least.x, each.x), std::max(least.y, each.y)};
      }
  return least;
}

inline glm::uvec2 needs_of(const VP::View &view,
                           std::string_view node,
                           glm::uvec2 cell,
                           CutReader read,
                           std::size_t depth) {
  const std::optional<Cut> cut = read(view, node);
  if (!cut)
    return cell;
  glm::uvec2 least{0, 0};
  const std::array<bool, 2> shows{cut->ratio > 0.0f, cut->ratio < 1.0f};
  for (std::size_t half = 0; half < half_ports.size(); ++half) {
    if (!shows[half])
      continue;
    const glm::uvec2 each = needs_in(view, node, half, cell, read, depth);
    least[cut->along] += each[cut->along];
    least[1 - cut->along] = std::max(least[1 - cut->along], each[1 - cut->along]);
  }
  if (shows[0] && shows[1])
    least[cut->along] += static_cast<std::uint32_t>(seam_width);
  return least;
}

// A split's ratio in a whole, moved the least way that leaves its halves, in its area,
// the room each needs, before and after; where the room holds both but no thousandth
// lands between them, shared as they need it. As given where the room does not hold
// both, so a fit never re-shares a seam it cannot open, which a window grown back would
// keep (F-366), and where the whole has no room past a seam.
inline float fit_ratio(const VP_VIEW::Rect &area,
                       const VP_VIEW::Rect &whole,
                       Cut cut,
                       std::uint32_t before,
                       std::uint32_t after) {
  const glm::length_t along = cut.along;
  const std::int64_t seam = std::min<std::int64_t>(seam_width, whole.extent[along]);
  if (std::int64_t{whole.extent[along]} - seam <= 0)
    return cut.ratio;
  const std::int64_t low = area.offset[along];
  const std::int64_t high = low + area.extent[along];
  // A ratio whose halves have what they need already stays, though a thousandth
  // either way would land them alike.
  if (const std::int64_t at = seam_at(whole, along, cut.ratio);
      at - low >= before && high - at - seam >= after)
    return cut.ratio;
  const auto [least, most] = ratios_between(whole, along, {low, high}, before, after);
  if (least <= most)
    return std::clamp(cut.ratio, least, most);
  const std::int64_t space = high - low - seam;
  const std::int64_t needs = std::int64_t{before} + after;
  if (space < needs)
    return cut.ratio;
  const std::int64_t first = needs == 0 ? space / 2 : space * before / needs;
  return std::clamp(std::round(steps_at(whole, along, low + first)) / ratio_steps,
                    1.0f / ratio_steps,
                    1.0f - 1.0f / ratio_steps);
}

// Along x and y, whether the low and the high end of an area moved: the seam bounding
// it there moved, as a line or a fit moved it.
using Ends = std::array<std::array<bool, 2>, 2>;

// The ratios that let every panel under a split, in its area, show at least a cell of
// text where the room allows, each seam moved no further than that needs, as the
// docking part sends them after a show, a restore or a move gave a half room again or
// took some (F-366): top-down, each split counting in the whole keeps its halves what
// needs_of says they need, then its halves' splits fit in what it leaves them. Only
// halves that show. The splits reach names fit so; below a seam that moved, as moved
// names those a line moved and as this fit moves one, a split along the same axis fits
// too, as its room changed at that end: the half there gets what it needs, the other
// keeps at most what it has, so a ratio typed there stays (F-366). The others keep
// their ratio, as those counting in no whole do. Depth bounds a view whose connections
// would cycle.
inline void fit_seams(const VP::View &view,
                      std::string_view split,
                      const VP_VIEW::Rect &area,
                      const VP_VIEW::Rect &room,
                      glm::uvec2 cell,
                      CutReader read,
                      std::span<const std::string> reach,
                      std::span<const std::string> moved,
                      std::vector<std::pair<std::string, float>> &fitted,
                      Ends ends = {},
                      std::size_t depth = 0) {
  const std::optional<Cut> cut = read(view, split);
  if (!cut || depth > view.connections.size())
    return;
  const glm::length_t along = cut->along;
  const bool counts = connected(view, split, whole_port);
  const bool reached = std::ranges::find(reach, split) != reach.end();
  float ratio = cut->ratio;
  if (counts && ratio > 0.0f && ratio < 1.0f &&
      (reached || ends[along][0] || ends[along][1])) {
    std::array<glm::uvec2, 2> need{needs_in(view, split, 0, cell, read),
                                   needs_in(view, split, 1, cell, read)};
    const Halves now = halves(area, room, along, ratio);
    for (std::size_t half = 0; half < need.size() && !reached; ++half)
      if (!ends[along][half])
        need[half][along] = std::min(need[half][along],
                                     (half == 0 ? now.first : now.second).extent[along]);
    ratio = fit_ratio(area, room, *cut, need[0][along], need[1][along]);
    if (ratio != cut->ratio)
      fitted.emplace_back(split, ratio);
  }
  const bool seam_moved =
      ratio != cut->ratio || std::ranges::find(moved, split) != moved.end();
  const Halves cut_in = halves(area, counts ? room : area, along, ratio);
  for (std::size_t half = 0; half < half_ports.size(); ++half) {
    Ends below = ends;
    below[along][1 - half] = seam_moved; // the end the seam bounds
    if (const VP::Connection *const seats =
            connection_from(view, split, half_ports[half]);
        seats && (half == 0 ? ratio > 0.0f : ratio < 1.0f))
      for (const VP::Endpoint &to : seats->to)
        if (to.port == area_port)
          fit_seams(view,
                    to.node,
                    half == 0 ? cut_in.first : cut_in.second,
                    room,
                    cell,
                    read,
                    reach,
                    moved,
                    fitted,
                    below,
                    depth + 1);
  }
}

// How long a bar of rows text cells, each cell long, is in an area whole long; none for
// no rows. Counted in 64 bits, as a bar's size param past 2^32 pixels of cells would
// wrap to a short bar.
inline std::uint32_t
bar_length(std::uint32_t rows, std::uint32_t cell, std::uint32_t whole) {
  if (rows == 0)
    return 0;
  const std::uint64_t length = std::uint64_t{rows} * cell + 2 * bar_pad;
  return static_cast<std::uint32_t>(std::min<std::uint64_t>(length, whole));
}

} // namespace
