// A rectangle in pixels, offset and extent as VkRect2D names them, and the palette role
// it is drawn in, or a blend of two, and how clear it is, so what lies under it shows
// through. The part that places a thing writes its Rect once, and drawing and hit testing
// read that same Rect, so what is drawn is what is clicked. One file for both languages
// (baseclasses/Both.h): C++ writes this struct and the shaders read it, 32 bytes a Rect,
// which the loader holds them to (RA03). So it names no values: Rect{} is the empty one,
// and one declared bare holds whatever lay there.
//
// "Wherefore also it is contained in the scripture, Behold, I lay in Sion a chief corner
// stone, elect, precious: and he that believeth on him shall not be confounded."
// 1 Peter 2:6
#ifndef CONTRACTS_RECT_H
#define CONTRACTS_RECT_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

struct Rect {
  ivec2 offset;    // its top left, in pixels from the window's top left
  uvec2 extent;    // its width and height, in pixels
  uint role;       // as contracts/Palette.h names the roles
  uint blend_role; // a second role, which its color blends toward
  float blend;     // how far: none at 0, all of it at 1
  float clear;     // how much of what lies under it shows through: none at 0, all at 1
};

VP_READS(Rects, Rect);

VP_BOTH_END

#ifdef __cplusplus

#include <cstdint>
#include <vector>

namespace VP_VIEW {

// Rects one C++ node hands another, as a list hands hit the rows it shows.
using Rects = std::vector<Rect>;

// Whether a point, in pixels as the pointer counts them, is in the Rect. Its right and
// bottom edges are out, so of two Rects that touch only one holds a point between them.
inline bool contains(const Rect &rect, glm::vec2 point) {
  const glm::vec2 from(rect.offset);
  const glm::vec2 to = from + glm::vec2(rect.extent);
  return point.x >= from.x && point.x < to.x && point.y >= from.y && point.y < to.y;
}

// A Rect by pixels larger each way than another, in a role, as a tip's frame and fill.
inline Rect grown(const Rect &rect, std::int32_t by, std::uint32_t role) {
  return {.offset = rect.offset - by,
          .extent = rect.extent + glm::uvec2(static_cast<std::uint32_t>(2 * by)),
          .role = role};
}

} // namespace VP_VIEW

#endif

#endif
