#include "contracts/Palette.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>

namespace {

// "And to know the love of Christ, which passeth knowledge, that ye might be filled with
// all the fulness of God." Ephesians 3:19

// Hands on the Rect its area gives as one Rect in a role of the theme, for a rects node
// to draw, as a strip a bar cuts draws nothing itself: a footer, in the menubar's color.
// None while the area has no room, as in perform mode.
class Fill final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string role = node.param<std::string>("role");
    const auto found = std::ranges::find(VP_VIEW::role_names, role);
    if (found == VP_VIEW::role_names.end())
      throw std::runtime_error(
          std::format("param role = {}: no role of theme.ini has that name", role));
    _role = static_cast<std::uint32_t>(found - VP_VIEW::role_names.begin());
    _area = &node.input<VP_VIEW::Rect>("area");
    _rects = node.upload<VP_VIEW::Rect>("rects", 1);
  }

  void cook(VP::Cook &frame) override {
    const bool room = _area->extent.x != 0 && _area->extent.y != 0;
    for (VP_VIEW::Rect &rect : frame.write(_rects, room ? 1 : 0))
      rect = {.offset = _area->offset, .extent = _area->extent, .role = _role};
  }

  std::uint32_t _role = 0;
  const VP_VIEW::Rect *_area = nullptr;
  VP::Upload<VP_VIEW::Rect> _rects;
};

} // namespace

VP_OPERATOR(Fill);
