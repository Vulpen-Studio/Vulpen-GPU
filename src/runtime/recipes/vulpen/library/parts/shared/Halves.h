#pragma once

#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Connections.h"

#include <algorithm>
#include <array>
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
// that ratio of the whole's room and the halves kept to the Rect (F-366); a split
// hiding a half gives it none and the other the whole, with no seam, its ratio kept for
// when both show again, as a panel hidden; so does a ratio of 0 or 1, which keeps none;
// and a bar cuts rows of text off a Rect's edge, a pad either side of them.
// In pixels: the gap a press on a split grabs, drawn whole, so what shows is what a press
// takes, and wide enough for a hand to find.
constexpr std::int32_t seam_width = 10;
constexpr std::int32_t seam_line = 4; // one nobody grabs, as a frame at a window's side
// What a bar's seam param names: a seam's width past its strip, a line's, or none.
constexpr std::array<std::string_view, 3> bar_seams{"yes", "line", "no"};
inline std::uint32_t bar_seam(std::string_view word) {
  return static_cast<std::uint32_t>(word == bar_seams[0]   ? seam_width
                                    : word == bar_seams[1] ? seam_line
                                                           : 0);
}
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
// The param of a split naming the half it gives no room, first or second, or none.
constexpr std::string_view hides_param = "hides";
constexpr std::string_view hides_none = "none";

struct Halves {
  VP_VIEW::Rect first{};
  VP_VIEW::Rect seam{};
  VP_VIEW::Rect second{};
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
// what a drag shows is what its let-go sets: each bound is a count of steps over them
// all, the very number the param's three decimals read back as.
inline float kept_open(float ratio, std::uint32_t whole, std::uint32_t cell) {
  const auto length = static_cast<std::int64_t>(whole);
  const std::int64_t room = length - std::min<std::int64_t>(seam_width, length);
  if (room <= 0)
    return ratio;
  const float needs =
      std::ceil(static_cast<float>(cell) / static_cast<float>(room) * ratio_steps);
  const float least = needs > ratio_steps / 2.0f ? 1.0f : std::max(needs, 1.0f);
  return std::clamp(ratio, least / ratio_steps, (ratio_steps - least) / ratio_steps);
}

// Whether a ratio leaves both halves room, a seam between them.
inline bool both_show(float ratio) {
  return ratio > 0.0f && ratio < 1.0f;
}

// The ratio a split lays its halves out at: its own, or, hiding one, the end that gives
// the other all.
inline float laid_ratio(float ratio, std::string_view hides) {
  return hides == half_ports[0] ? 0.0f : hides == half_ports[1] ? 1.0f : ratio;
}

// How a split cuts, as a view holds it: along x, 0, or y, 1, at the ratio it lays its
// halves out at; and the ratio it is set to, which one hiding a half keeps.
struct Cut {
  glm::length_t along = 0;
  float ratio = 0.0f;
  float kept = 0.0f;
};

// What reads a node's cut from a view, as the part handing it reads views; none for a
// node that is no split.
using CutReader = std::optional<Cut> (*)(const VP::View &, std::string_view);

// A split as the view runs it, each recipe a node uses unfolded: its own axis and ratio;
// none for a node lacking either, as a bar.
inline std::optional<Cut> cut_of(const VP::View &view, std::string_view node) {
  const VP::Node *const found = view.node(node);
  const VP::Param *const axis = found ? found->param("axis") : nullptr;
  const VP::Param *const ratio = axis ? found->param("ratio") : nullptr;
  if (!ratio)
    return std::nullopt;
  Cut cut{.along = axis->value == "y" ? 1 : 0};
  cut.kept = VP::number_in<float>(ratio->value).value_or(cut.kept);
  const VP::Param *const hides = found->param(hides_param);
  cut.ratio = laid_ratio(cut.kept, hides ? std::string_view(hides->value) : hides_none);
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

// What writes a split's ratio into a view, as the part handing it writes views.
using CutWriter = void (*)(VP::View &, std::string_view, float);

// Where each split's seam lies along its axis, as a share of the whole, kept to the
// place its dock has: as a line found the docks before it moved one, so a push after it
// knows where they were (F-366). Every half walked, a hidden one too, its seams at its
// edge, as none that shows; a split counting in no whole at its share of its place.
// Depth bounds a view whose connections would cycle.
struct Spot {
  std::string split;
  float at = 0.0f;
  bool cuts = false;  // a seam, its ratio between 0 and 1
  bool shown = false; // in a half every dock above gives room
};
using Spots = std::vector<Spot>;

inline void spots_in(const VP::View &view,
                     std::string_view node,
                     std::array<std::pair<float, float>, 2> place,
                     CutReader read,
                     Spots &spots,
                     bool shown = true,
                     std::size_t depth = 0) {
  const std::optional<Cut> cut = read(view, node);
  if (!cut || depth > view.connections.size())
    return;
  const auto [low, high] = place[cut->along];
  const float at = connected(view, node, whole_port)
                       ? std::clamp(cut->ratio, low, std::max(low, high))
                       : low + std::clamp(cut->ratio, 0.0f, 1.0f) * (high - low);
  spots.push_back({.split = std::string(node),
                   .at = at,
                   .cuts = cut->ratio > 0.0f && cut->ratio < 1.0f,
                   .shown = shown});
  for (std::size_t half = 0; half < half_ports.size(); ++half)
    if (const VP::Connection *const seats = connection_from(view, node, half_ports[half]))
      for (const VP::Endpoint &to : seats->to)
        if (to.port == area_port) {
          std::array<std::pair<float, float>, 2> inside = place;
          (half == 0 ? inside[cut->along].second : inside[cut->along].first) = at;
          spots_in(view,
                   to.node,
                   inside,
                   read,
                   spots,
                   shown && (half == 0 ? cut->ratio > 0.0f : cut->ratio < 1.0f),
                   depth + 1);
        }
}

// Along x and y, the whole a desk's docks count in, from end to end.
constexpr std::array<std::pair<float, float>, 2> whole_place{
    {{0.0f, 1.0f}, {0.0f, 1.0f}}};

inline const Spot *spot_of(const Spots &spots, std::string_view split) {
  const auto found = std::ranges::find(spots, split, &Spot::split);
  return found == spots.end() ? nullptr : &*found;
}

// The splits whose seam lies elsewhere than before, as a line or a push moved it, or the
// place its dock has: those fit_seams fits below (F-366).
inline std::vector<std::string> moved_since(const VP::View &view,
                                            std::string_view root,
                                            const Spots &before,
                                            CutReader read) {
  Spots now;
  spots_in(view, root, whole_place, read, now);
  std::vector<std::string> moved;
  for (const Spot &spot : now)
    if (const Spot *const was = spot_of(before, spot.split);
        was && std::abs(was->at - spot.at) >= 0.5f / ratio_steps)
      moved.push_back(spot.split);
  return moved;
}

// The splits from the outermost down to a node, each with the half seating the next,
// read up through the area connections; depth bounds a view whose connections would
// cycle.
inline std::vector<std::pair<std::string, std::size_t>> way_to(const VP::View &view,
                                                               std::string_view node) {
  std::vector<std::pair<std::string, std::size_t>> way;
  for (std::string at(node); way.size() <= view.connections.size();) {
    const VP::Connection *const into = connection_into(view, at, area_port);
    const auto half =
        into ? std::ranges::find(half_ports, into->from.port) : half_ports.end();
    if (half == half_ports.end())
      break;
    way.emplace(way.begin(),
                into->from.node,
                static_cast<std::size_t>(half - half_ports.begin()));
    at = into->from.node;
  }
  return way;
}

// The Rect a node lays out in: its splits from the outermost down, each laid out as
// halves lays it, in the room for those counting in it.
inline VP_VIEW::Rect area_of(const VP::View &view,
                             std::string_view node,
                             const VP_VIEW::Rect &room,
                             CutReader read) {
  VP_VIEW::Rect area = room;
  for (const auto &[split, half] : way_to(view, node))
    if (const std::optional<Cut> cut = read(view, split)) {
      const Halves cut_in = halves(
          area, connected(view, split, whole_port) ? room : area, cut->along, cut->ratio);
      area = half == 0 ? cut_in.first : cut_in.second;
    }
  return area;
}

// The splits a node holds that cut a seam along an axis, counting in the whole, through
// the halves that show, as nearest_in walks them.
inline void seams_along(const VP::View &view,
                        std::string_view node,
                        glm::length_t along,
                        CutReader read,
                        std::vector<std::string> &seams,
                        std::size_t depth = 0) {
  const std::optional<Cut> cut = read(view, node);
  if (!cut || depth > view.connections.size())
    return;
  if (cut->along == along && cut->ratio > 0.0f && cut->ratio < 1.0f &&
      connected(view, node, whole_port))
    seams.emplace_back(node);
  for (std::size_t half = 0; half < half_ports.size(); ++half)
    if (const VP::Connection *const seats = connection_from(view, node, half_ports[half]);
        seats && (half == 0 ? cut->ratio > 0.0f : cut->ratio < 1.0f))
      for (const VP::Endpoint &to : seats->to)
        if (to.port == area_port)
          seams_along(view, to.node, along, read, seams, depth + 1);
}

// A seam moved toward a ratio, outward on a side, 1 its high one, as a drag toward it
// would move it: kept_beside's bound, the steps a ratio keeps, never back. Written into
// the view, so the next push reads it, and listed where it moved.
inline void push_seam(VP::View &view,
                      const std::string &split,
                      float to,
                      std::size_t side,
                      const VP_VIEW::Rect &room,
                      glm::uvec2 cell,
                      CutReader read,
                      CutWriter write,
                      std::vector<std::pair<std::string, float>> &pushed) {
  const std::optional<Cut> cut = read(view, split);
  if (!cut || (side == 1 ? to <= cut->ratio : to >= cut->ratio))
    return;
  const float step = 1.0f / ratio_steps;
  const float kept = kept_beside(view,
                                 split,
                                 area_of(view, split, room, read),
                                 room,
                                 *cut,
                                 to,
                                 cell[cut->along],
                                 read);
  const float ratio =
      std::clamp(std::round(kept * ratio_steps) / ratio_steps, step, 1.0f - step);
  if (side == 1 ? ratio <= cut->ratio : ratio >= cut->ratio)
    return;
  write(view, split, ratio);
  pushed.emplace_back(split, ratio);
}

// The seams bounding a panel on one side along an axis, 1 its high one, each counting in
// the whole and cutting a seam, from the panel's own out.
inline std::vector<std::string> bounds_of(const VP::View &view,
                                          std::string_view bar,
                                          glm::length_t along,
                                          std::size_t side,
                                          CutReader read) {
  std::vector<std::string> bounds;
  const auto way = way_to(view, bar);
  for (auto step = way.rbegin(); step != way.rend(); ++step)
    if (const std::optional<Cut> cut = read(view, step->first);
        cut && cut->along == along && step->second == 1 - side && cut->ratio > 0.0f &&
        cut->ratio < 1.0f && connected(view, step->first, whole_port))
      bounds.push_back(step->first);
  return bounds;
}

// The seams past a panel's own on a side that lay inside the room it gets back, before
// the line, as far as the edge given, each cutting a seam that showed, as one a person
// dragged there: each bound past its own, and each seam along the axis the bounds' other
// halves hold. Where each lay, from where the panel's own lay out, the farthest first.
inline std::vector<std::pair<float, std::string>>
inside_room(const VP::View &view,
            std::span<const std::string> bounds,
            glm::length_t along,
            std::size_t side,
            std::pair<float, float> was_edge,
            const Spots &before,
            CutReader read) {
  const auto [was, edge] = was_edge;
  std::vector<std::pair<float, std::string>> inside;
  for (std::size_t at = 0; at < bounds.size(); ++at) {
    std::vector<std::string> seams;
    if (at > 0)
      seams.push_back(bounds[at]);
    if (const VP::Connection *const seats =
            connection_from(view, bounds[at], half_ports[side]))
      for (const VP::Endpoint &to : seats->to)
        if (to.port == area_port)
          seams_along(view, to.node, along, read, seams);
    for (std::string &seam : seams)
      if (const Spot *const lay = spot_of(before, seam);
          lay && lay->cuts && lay->shown && (side == 1 ? lay->at < edge : lay->at > edge))
        inside.emplace_back(side == 1 ? std::max(lay->at, was) : std::min(lay->at, was),
                            std::move(seam));
  }
  std::ranges::sort(inside, [&](const auto &one, const auto &other) {
    return side == 1 ? one.first > other.first : one.first < other.first;
  });
  return inside;
}

// The share of their size the panels in the way keep as a panel's seam moves out to an
// edge: all, or what takes half of the room left past it, up to the next seam not inside
// or the whole's end, so the panel giving the room is never left a sliver (F-366).
inline float kept_share(const VP::View &view,
                        std::span<const std::pair<float, std::string>> inside,
                        glm::length_t along,
                        std::size_t side,
                        std::pair<float, float> was_edge,
                        CutReader read) {
  float share = 1.0f;
  for (const auto &[lay, seam] : inside) {
    std::vector<std::string> past = bounds_of(view, seam, along, side, read);
    if (const VP::Connection *const seats = connection_from(view, seam, half_ports[side]))
      for (const VP::Endpoint &to : seats->to)
        if (to.port == area_port)
          seams_along(view, to.node, along, read, past);
    const auto [was, edge] = was_edge;
    float left = side == 1 ? 1.0f - edge : edge;
    for (const std::string &split : past)
      if (std::ranges::find(inside, split, [](const auto &in) { return in.second; }) ==
          inside.end())
        left = std::min(left, (read(view, split)->ratio - edge) * (side == 1 ? 1 : -1));
    if (left > 0.0f)
      share = std::min(share, left / 2 / std::abs(lay - was));
  }
  return share;
}

// A seam a push moved in a room with no size, inside the room a panel got back past a
// bound that cut no seam before, at the room's end: once a room has size, it moves on to
// the ratio it was pushed toward and the share of that room the bound's new seam takes,
// as push_side moves it with a room, unless a line moved it since (settle, F-366).
struct Owed {
  std::string split;
  glm::length_t along = 0;
  std::size_t side = 0;
  float to = 0.0f;   // the ratio it was pushed toward, without the seam's share
  float left = 0.0f; // where the push left it
};

// On one side of a panel along an axis, 1 its high one, the seam bounding it moves out to
// the edge given; first each seam past it that lay inside the room the panel gets back,
// or past it by a sliver, all its panel would keep, moves out as far as that bound did,
// so the panels between keep their size, in the way, and the one past that seam gives the
// room back (F-366, the lead's pick), to half of what is left (kept_share). The farthest
// first, each as far as a drag would go, so where the room is too small the panel that
// took it keeps a cell; the fit after the push gives those in the way theirs. Any other
// seam past it stays. Given owed, the room has no size: the seam's share is owed (Owed).
inline void push_side(VP::View &view,
                      std::string_view bar,
                      std::pair<glm::length_t, std::size_t> along_side,
                      float edge,
                      const Spots &before,
                      const VP_VIEW::Rect &room,
                      glm::uvec2 cell,
                      std::pair<CutReader, CutWriter> read_write,
                      std::vector<std::pair<std::string, float>> &pushed,
                      std::vector<Owed> *owed = nullptr,
                      float sliver = 0.5f / ratio_steps) {
  const auto [along, side] = along_side;
  const auto [read, write] = read_write;
  const std::vector<std::string> bounds = bounds_of(view, bar, along, side, read);
  if (bounds.empty())
    return;
  const Spot *const own = spot_of(before, bounds.front());
  const float was = own ? own->at : edge;
  // A bound that cut no seam before, as its half hid, at the room's end, cuts one now,
  // as wide as the panels in the way, which ran to that end with none, would lose: they
  // move that much further. One whose area ends at a seam above it lay on that seam,
  // which the far half ended at already, so they move as far as the bound alone.
  const std::int64_t wide = room.extent[along];
  const bool at_end = side == 1 ? was <= 0.0f : was >= 1.0f;
  const bool owes = own && !own->cuts && at_end;
  const float seam =
      owes && !owed && wide > seam_width
          ? static_cast<float>(seam_width) / static_cast<float>(wide - seam_width)
          : 0.0f;
  const float shift = edge - was + (side == 1 ? seam : -seam);
  if (side == 1 ? edge > was : edge < was) {
    const float past = edge + (side == 1 ? sliver : -sliver);
    const auto inside = inside_room(view, bounds, along, side, {was, past}, before, read);
    const float lost = 1.0f - kept_share(view, inside, along, side, {was, edge}, read);
    for (const auto &[lay, taken] : inside) {
      const float to = lay + shift - (lay - was) * lost;
      push_seam(view, taken, to, side, room, cell, read, write, pushed);
      if (const std::optional<Cut> cut = read(view, taken); owes && owed && cut)
        owed->push_back({taken, along, side, to, cut->ratio});
    }
  }
  push_seam(view, bounds.front(), edge, side, room, cell, read, write, pushed);
}

// A panel given room again gets back the place it had, wanted along x and y as shares
// of the whole: on each side, push_side (F-366). In view, a copy.
inline void push_room(VP::View &view,
                      std::string_view bar,
                      const std::array<std::pair<float, float>, 2> &wanted,
                      const Spots &before,
                      const VP_VIEW::Rect &room,
                      glm::uvec2 cell,
                      CutReader read,
                      CutWriter write,
                      std::vector<std::pair<std::string, float>> &pushed,
                      std::vector<Owed> *owed = nullptr) {
  for (glm::length_t along = 0; along < 2; ++along)
    for (std::size_t side = 0; side < 2; ++side)
      push_side(view,
                bar,
                {along, side},
                side == 0 ? wanted[along].first : wanted[along].second,
                before,
                room,
                cell,
                {read, write},
                pushed,
                owed);
}

// What pushes in a room with no size owed, in the room that has some (Owed): each seam a
// line left where the push did moves on, in order, as a drag would (push_seam).
inline void settle(VP::View &view,
                   std::span<const Owed> owed,
                   const VP_VIEW::Rect &room,
                   glm::uvec2 cell,
                   CutReader read,
                   CutWriter write,
                   std::vector<std::pair<std::string, float>> &pushed) {
  for (const Owed &one : owed) {
    const std::int64_t wide = room.extent[one.along];
    const std::optional<Cut> cut = read(view, one.split);
    // As the lines kept it, to the step a ratio keeps.
    if (!cut || std::abs(cut->ratio - one.left) > 0.5f / ratio_steps ||
        wide <= seam_width)
      continue;
    const float seam =
        static_cast<float>(seam_width) / static_cast<float>(wide - seam_width);
    push_seam(view,
              one.split,
              one.to + (one.side == 1 ? seam : -seam),
              one.side,
              room,
              cell,
              read,
              write,
              pushed);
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

struct BarCut {
  VP_VIEW::Rect strip{};
  VP_VIEW::Rect rest{};
};

// What a bar cuts off an area: a strip of size text cells, each cell long, at the start
// of the axis or its end, a size under 1 that share of a one-cell bar, its pad shrunk
// with it; and the rest, past a gap parting the two, kept while the strip has no room. A
// size past what 32 bits count, as 4294967295 is once read as a float, or infinite, is
// every cell there is, since a cast past them is undefined.
inline BarCut bar_cut(const VP_VIEW::Rect &area,
                      glm::length_t along,
                      bool at_end,
                      float size,
                      std::uint32_t gap,
                      std::uint32_t cell) {
  const std::uint32_t whole = area.extent[along];
  const std::uint32_t cells =
      size >= 4294967296.0f ? ~0u : static_cast<std::uint32_t>(size);
  const std::uint32_t length =
      size < 1.0f ? std::min(whole,
                             static_cast<std::uint32_t>(std::lround(
                                 size * static_cast<float>(bar_length(1, cell, whole)))))
                  : bar_length(cells, cell, whole);
  const std::uint32_t parted = std::min(whole - length, gap);
  BarCut cut{.strip = area, .rest = area};
  cut.strip.extent[along] = length;
  cut.rest.extent[along] = whole - length - parted;
  if (at_end)
    cut.strip.offset[along] += static_cast<std::int32_t>(whole - length);
  else
    cut.rest.offset[along] += static_cast<std::int32_t>(length + parted);
  return cut;
}

} // namespace
