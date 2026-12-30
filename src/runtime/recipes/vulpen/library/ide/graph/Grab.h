#pragma once

#include "Eye.h"
#include "Layout.h"
#include "Level.h"
#include "Places.h"
#include "Sight.h"
#include "Stateless.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: what a press on a box holds, and
// how a drag or an arrow moves the boxes and makes them larger.
namespace {

// "And immediately Jesus stretched forth his hand, and caught him, and said unto him, O
// thou of little faith, wherefore didst thou doubt?" Matthew 14:31

// A box pressed: which, where the pointer was then, the boxes a drag moves, each with
// where it was then, and whether it has been dragged, or is a press let go where it was;
// whether shift was held then, and whether the box was selected already, which a press
// let go where it was then takes out; and where the box was from the graph's top left,
// which snaps to the ground's lines. Or a corner of a box pressed, which a drag pulls
// while the opposite corner stays: whether it is a left one and whether a top one, and
// the boxes it pulls, the one pressed first, then the others selected.
struct Grab {
  std::size_t box = 0;
  glm::vec2 from{};
  std::vector<std::pair<std::size_t, glm::ivec2>> moving;
  bool moved = false;
  bool shifted = false;
  bool takes_out = false;
  glm::ivec2 at{};
  std::optional<glm::bvec2> corner;
  std::vector<Pulled> pulled;
  bool divider = false; // the divider over the box's preview, which a drag moves
};

// What moving a box changes: where a person put the boxes, and that the level is laid out
// again; how near the eye is, which a drag counts in; and the lines undo could take back,
// which a change is remembered with.
struct Ground {
  Level &level;
  Places &places;
  const Eye &eye;
  std::size_t lines = 0;
};

// The corner, or the divider, of a box pressed at a point, and were the box selected
// already, the corner of every other box selected, which a drag pulls alike.
Grab corner_grabbed(const Level &level, const Under &under, glm::vec2 from, bool was) {
  Grab grab{
      .box = under.box, .from = from, .corner = under.corner, .divider = under.divider};
  const std::span<const Placed> placed = level.placed();
  const auto pulls = [&](std::size_t at) {
    grab.pulled.push_back({.box = at,
                           .at = placed[at].at,
                           .extent = glm::ivec2(placed[at].extent),
                           .least = glm::ivec2(placed[at].least),
                           .natural = glm::ivec2(placed[at].natural),
                           .split = placed[at].split,
                           .split_natural = placed[at].split_natural,
                           .rows_natural = placed[at].rows_natural,
                           .preview_natural = placed[at].preview_natural,
                           .divided = placed[at].divided});
  };
  pulls(under.box);
  for (std::size_t at = 0; was && !under.divider && at < placed.size(); ++at)
    if (at != under.box && level.selected(level.box(at).name))
      pulls(at);
  return grab;
}

// The corner grabbed follows the pointer and the opposite one stays, its edges snapping
// to the ground's lines, or to the size the box's rows need where that lies nearer, and
// a line farther at a time while the box would be smaller than the least any box may
// be; every other box selected changes as much, down to its own least. A size its rows
// need anyway leaves the .ini. A left or a top corner moves the boxes too. The first
// pull places every box where it shows, as a drag does, so a box made larger moves no
// other.
void pull(Grab &grab, const Ground &ground, glm::vec2 to) {
  const glm::bvec2 corner = *grab.corner;
  if (!grab.moved) {
    ground.places.remember(ground.lines);
    ground.places.hold(ground.level.boxes(), ground.level.placed());
  }
  const glm::vec2 by = (to - grab.from) / ground.eye.zoom();
  const Pulled &first = grab.pulled.front();
  glm::ivec2 low = first.at;
  glm::ivec2 high = first.at + first.extent;
  for (const int axis : {0, 1}) {
    std::int32_t &edge = corner[axis] ? low[axis] : high[axis];
    const std::int32_t natural =
        corner[axis] ? high[axis] - first.natural[axis] : low[axis] + first.natural[axis];
    const float wanted = static_cast<float>(edge) + by[axis];
    const std::int32_t line = line_near(wanted);
    edge = std::abs(wanted - static_cast<float>(natural)) <
                   std::abs(wanted - static_cast<float>(line))
               ? natural
               : line;
    if (const std::int32_t short_by = first.least[axis] - (high[axis] - low[axis]);
        short_by > 0)
      edge += (corner[axis] ? -1 : 1) * (short_by + line_spacing - 1) / line_spacing *
              line_spacing;
  }
  for (const Pulled &pulled : grab.pulled) {
    glm::ivec2 from = pulled.at + (low - first.at);
    glm::ivec2 end = pulled.at + pulled.extent + (high - first.at - first.extent);
    for (const int axis : {0, 1})
      if (corner[axis])
        from[axis] = std::min(from[axis], end[axis] - pulled.least[axis]);
      else
        end[axis] = std::max(end[axis], from[axis] + pulled.least[axis]);
    const std::string &name = ground.level.box(pulled.box).name;
    if (pulled.split < pulled.extent.y)
      ground.places.share(name, pulled, from, end, corner.y, ground.level.cell());
    else
      ground.places.size(name, end - from, pulled.natural);
    if (corner.x || corner.y)
      ground.places.put(name, from);
  }
  grab.moved = true;
  ground.level.lay_anew();
}

// The divider over a box's preview follows the pointer, snapping to whole rows above
// it, the box as tall as it was, so its rows' part and its preview share that: kept as
// Places::share keeps a pull. The box's place is its own, so no other box moves.
void move_divider(Grab &grab, const Ground &ground, glm::vec2 to) {
  if (!grab.moved)
    ground.places.remember(ground.lines);
  const Pulled &pulled = grab.pulled.front();
  const float wanted =
      static_cast<float>(pulled.split) + (to.y - grab.from.y) / ground.eye.zoom();
  const std::int32_t split = Layout::split_near(
      pulled.rows_natural, pulled.extent.y, wanted, ground.level.cell());
  const glm::ivec2 from = pulled.at;
  Pulled shared = pulled;
  shared.split = split;
  ground.places.share(ground.level.box(pulled.box).name,
                      shared,
                      from,
                      from + pulled.extent,
                      false,
                      ground.level.cell());
  grab.moved = true;
  ground.level.lay_anew();
}

// Once the pointer moved a few pixels, so a press that wobbles is still a press. The
// first drag places every box of the view where it shows, so a box moved moves no
// other, and a node added later shows under the boxes placed. While straight, the boxes
// move left and right or up and down alone.
void drag(Grab &grab, const Ground &ground, glm::vec2 to, bool straight) {
  const std::span<const Placed> placed = ground.level.placed();
  if (grab.box >= placed.size() ||
      (!grab.moved && glm::length(to - grab.from) < drag_least))
    return;
  if (grab.divider) {
    move_divider(grab, ground, to);
    return;
  }
  if (grab.corner) {
    pull(grab, ground, to);
    return;
  }
  if (!grab.moved) {
    ground.places.remember(ground.lines);
    ground.places.hold(ground.level.boxes(), placed);
  }
  grab.moved = true;
  const glm::vec2 moved = (to - grab.from) / ground.eye.zoom();
  // The box grabbed snaps to the ground's lines, the others going as far; with shift,
  // along the axis it went farther on alone, the other as it was.
  glm::ivec2 by{line_near(static_cast<float>(grab.at.x) + moved.x) - grab.at.x,
                line_near(static_cast<float>(grab.at.y) + moved.y) - grab.at.y};
  if (straight)
    (std::abs(moved.x) >= std::abs(moved.y) ? by.y : by.x) = 0;
  for (const auto &[box, offset] : grab.moving)
    ground.places.put(ground.level.box(box).name, offset + by);
  ground.level.lay_anew(); // so this frame shows them there
}

// The boxes selected a line of the ground over, the one selected last onto the next
// line that way and the others as far, as a drag takes them; whether any was. Where
// that box is comes from its place, which the presses before it this frame moved, as
// the boxes are laid out again only after the keys.
bool nudge(const Ground &ground, glm::ivec2 way) {
  const std::span<const Placed> placed = ground.level.placed();
  const std::span<const std::string> selection = ground.level.selection();
  const auto lead =
      std::find_if(selection.rbegin(), selection.rend(), [&](const std::string &name) {
        return ground.level.find(name) < placed.size();
      });
  if (lead == selection.rend())
    return false;
  ground.places.remember(ground.lines);
  ground.places.hold(ground.level.boxes(), placed);
  const glm::ivec2 at = ground.places.arranged().places.at(*lead);
  glm::ivec2 by{};
  for (const int axis : {0, 1})
    if (way[axis] != 0)
      by[axis] = line_past(at[axis], way[axis]) - at[axis];
  for (const Box &box : ground.level.boxes().boxes)
    if (ground.level.selected(box.name))
      ground.places.put(box.name, ground.places.arranged().places.at(box.name) + by);
  ground.level.lay_anew();
  return true;
}

} // namespace
