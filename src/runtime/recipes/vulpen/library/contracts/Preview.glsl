// An image a node of a view makes, shown where a part puts it, as a graph's box shows its
// node's behind its rows, or a pin at a panel's size: the Rect it fills, the image's
// index among the sampled ones (Cook::preview), and how clear it is, so what lies under
// it shows through. A pin's shows as large as fits at the image's own aspect, centered; a
// box's fills the Rect at that aspect, cut at its edges, the part from and to of it shown,
// as a pan and a zoom move it, and only where shown says, as an area's edge or a strip
// over the box cuts it.

// "For now we see through a glass, darkly; but then face to face: now I know in part; but
// then shall I know even as also I am known." 1 Corinthians 13:12

struct Preview {
  ivec2 offset; // the top left of the Rect it fills, in pixels from the window's
  uvec2 extent; // and its width and height, in pixels
  uint image;   // the image's index in textures[]; 0 for none, which shows nothing
  float clear;  // how much of what lies under it shows through: none at 0, all at 1
  vec2 from;    // with fills, the part of what fills the Rect that shows, from its top
  vec2 to;      // left to its bottom right, as fractions of it: all of it from 0 to 1
  ivec2 shown;        // with fills, the part of the Rect drawn, its top left and size, in
  uvec2 shown_extent; // pixels, which draws what of the image lies there
  uint fills;   // 1 to fill the Rect, 0 to show as large as fits
};

VP_READS(Previews, Preview);
