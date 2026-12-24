// An image a node of a view makes, shown where a part puts it, as a graph's box shows its
// node's behind its rows, or a pin at a panel's size: the Rect it fills, the image's
// index among the sampled ones (Cook::preview), and how clear it is, so what lies under
// it shows through. A pin's shows as large as fits at the image's own aspect, centered; a
// box's fills the Rect at that aspect, cut at its edges, the part from and to of it
// shown, as a pan and a zoom move it, and only where shown says, as an area's edge cuts
// it. One file for both languages (baseclasses/Both.h): C++ writes this struct and the
// previews' shaders read it, 64 bytes a Preview, which the loader holds them to (RA03).
// One written without fills shows letterboxed, as a pin's, and nothing reads its from and
// to then.
//
// "For the invisible things of him from the creation of the world are clearly seen, being
// understood by the things that are made, even his eternal power and Godhead; so that
// they are without excuse:" Romans 1:20
#ifndef CONTRACTS_PREVIEW_H
#define CONTRACTS_PREVIEW_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

struct Preview {
  ivec2 offset;       // the top left of the Rect it fills, in pixels from the window's
  uvec2 extent;       // and its width and height, in pixels
  uint image;         // the image's index in textures[]; 0 for none, which shows nothing
  float clear;        // how much of what lies under it shows through: none at 0, all at 1
  vec2 from;          // with fills, the part of what fills the Rect that shows, from its
  vec2 to;            // top left to its bottom right, as fractions of it: all from 0 to 1
  ivec2 shown;        // with fills, the part of the Rect drawn, its top left and size, in
  uvec2 shown_extent; // pixels, which draws what of the image lies there
  uint fills;         // 1 to fill the Rect, 0 to show as large as fits
  uint spare;         // nothing: it fills a Preview to the 64 bytes a shader steps by
};

VP_READS(Previews, Preview);

VP_BOTH_END

#endif
