// An image a node of a view makes, shown where a part puts it, as a graph's box shows its
// node's behind its rows, or a pin at a panel's size: the Rect it fills, at the image's
// own aspect and centered, the image's index among the sampled ones (Cook::preview), and
// how clear it is, so what lies under it shows through.

// "For now we see through a glass, darkly; but then face to face: now I know in part; but
// then shall I know even as also I am known." 1 Corinthians 13:12

struct Preview {
  ivec2 offset; // the top left of the Rect it fills, in pixels from the window's
  uvec2 extent; // and its width and height, in pixels
  uint image;   // the image's index in textures[]; 0 for none, which shows nothing
  float clear;  // how much of what lies under it shows through: none at 0, all at 1
};

VP_READS(Previews, Preview);
