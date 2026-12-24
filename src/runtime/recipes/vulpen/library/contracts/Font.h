// A font as glyphs reads it: its cell, and how the atlas image lays its glyphs out,
// kept together so text is measured with the font it is drawn in. Every glyph has a cell
// of the widest one's width, on screen as in the atlas; where each starts its writer says
// (Character's x), as letters are as wide as they are drawn. One file for both languages
// (baseclasses/Both.h): C++ writes this struct and the glyphs' shaders read it, 40 bytes
// a Font, which the loader holds them to (RA03). After it, what only C++ reads.
//
// "I am Alpha and Omega, the beginning and the end, the first and the last."
// Revelation 22:13
#ifndef CONTRACTS_FONT_H
#define CONTRACTS_FONT_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

struct Font {
  uvec2 cell;   // a glyph's room: the widest one's width, and the height, in pixels
  uvec2 base;   // the cell at zoom 1, which a layout that keeps its size whatever the
                // zoom counts in, as the graph's boxes on its ground
  uvec2 atlas;  // the atlas image's width and height, in pixels
  uint columns; // of cells in a row of the atlas
  uint first;   // the code of its first glyph
  uint count;   // how many glyphs follow from it, row by row
  uint spare;   // nothing: a shader steps a list of them by 40 bytes, which this fills
};

VP_READS(Fonts, Font);

VP_BOTH_END

#ifdef __cplusplus

#include <array>
#include <cstddef>
#include <cstdint>

namespace VP_VIEW {

// The characters a font bakes, printable ASCII from the space to the tilde. The glyphs
// part draws each byte past them as ?, so a part that takes typed text may keep a
// character past ASCII, as a path holds one, and show it so (F-270).
inline constexpr char first_printable = ' ';
inline constexpr char last_printable = '~';

inline constexpr std::size_t printable_count = last_printable - first_printable + 1;

// The font as C++ that lays text out reads it: the Font glyphs draws with, and how far
// each printable character moves the next one on, in pixels at the font's size, as a
// proportional face's letters are as wide as they are drawn, so text is measured with
// the font that draws it. A monospace layout counts in cells and reads only the Font.
struct Metrics {
  Font font{};
  std::array<std::uint32_t, printable_count> advance{};
};

// Where a row of text starts at or past a y, in pixels, on the rows' grid every part
// laying rows out keeps, a whole number of cells from the window's top, so the rows of
// panels side by side line up whatever their edges, as a tree's beside an editor's and a
// terminal's; with up set, at or before it, as rows counted up from an area's bottom.
inline std::int32_t row_on_grid(std::int32_t y, std::uint32_t cell, bool up = false) {
  const auto tall = static_cast<std::int32_t>(cell);
  if (tall <= 0)
    return y;
  const std::int32_t past = (y % tall + tall) % tall; // below the grid's row above
  return past == 0 ? y : up ? y - past : y + tall - past;
}

} // namespace VP_VIEW

#endif

#endif
