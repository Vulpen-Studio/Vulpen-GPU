#include "contracts/Font.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Halves.h"
#include "shared/Params.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>

namespace {

// "For the word of God is quick, and powerful, and sharper than any twoedged sword,
// piercing even to the dividing asunder of soul and spirit, and of the joints and marrow,
// and is a discerner of the thoughts and intents of the heart." Hebrews 4:12

// Cuts a bar off one edge of the Rect its area gives, size text cells across: rows at the
// top or bottom, columns at the left or right, so it follows the font. A size under 1 is
// that share of a one-cell bar, its pad shrunk with it, as a footer a quarter of the
// menubar's height. It hands on the bar as strip and what is left as rest, so a strip of
// tabs and the content under it never wait on each other, and neither knows the other's
// size. A bar has no seam, so at a side it seats a panel of a set width; a size of 0
// leaves it no room at all. With seam = yes a seam's width parts the strip from the rest,
// kept while the strip has no room, where its host draws a divider that a drag hides the
// bar by and shows it again; with seam = line a line's width, where its host draws a
// frame's side, which nobody grabs.
class Bar final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string edge = node.param<std::string>("edge");
    check_word("edge", edge, {"top", "bottom", "left", "right"});
    _along = edge == "left" || edge == "right" ? 0 : 1;
    _far = edge == "bottom" || edge == "right";
    _size = node.param<float>("size");
    if (!(_size >= 0.0f && (_size < 1.0f || _size == std::floor(_size))))
      throw std::runtime_error(std::format(
          "param size = {}: whole text cells, or a share of one under 1, as 0.25",
          _size));
    const std::string seam = node.param<std::string>("seam");
    check_word("seam", seam, {bar_seams[0], bar_seams[1], bar_seams[2]});
    _seam = bar_seam(seam);
    _area = &node.input<VP_VIEW::Rect>(area_port);
    _font = &node.input<VP_VIEW::Metrics>("font");
    _strip = &node.output<VP_VIEW::Rect>("strip");
    _rest = &node.output<VP_VIEW::Rect>("rest");
  }

  void cook(VP::Cook &) override {
    const BarCut cut =
        bar_cut(*_area, _along, _far, _size, _seam, _font->font.cell[_along]);
    *_strip = cut.strip;
    *_rest = cut.rest;
  }

  glm::length_t _along = 1; // 0 for x, 1 for y: the axis its size runs along
  bool _far = false;        // at the bottom or the right
  float _size = 0;          // text cells, or under 1 a share of a one-cell bar
  std::uint32_t _seam = 0;  // pixels parting the strip from the rest
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  VP_VIEW::Rect *_strip = nullptr;
  VP_VIEW::Rect *_rest = nullptr;
};

} // namespace

VP_OPERATOR(Bar);
