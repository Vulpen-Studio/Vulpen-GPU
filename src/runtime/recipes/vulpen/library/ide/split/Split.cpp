#include "contracts/Font.h"
#include "contracts/Palette.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Halves.h"
#include "shared/Params.h"

#include <cstdint>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

// "And before him shall be gathered all nations: and he shall separate them one from
// another, as a shepherd divideth his sheep from the goats:" Matthew 25:32

constexpr std::uint32_t backing = 2; // the ground under both Rects, then the seam
constexpr std::string_view font_port = "font";

// Divides the Rect its area gives in two along its axis, the first taking its ratio of
// the room the seam between them leaves. A press on the seam grabs it, both Rects follow
// the pointer, and letting go sends param set, so the log keeps one line a drag and a
// replay puts the seam back (V08). It sends it as a person's line, so undo in its view,
// as `ide: undo` in the ide, takes the drag back as one step. Given a font's metrics, a
// drag leaves each half at least a cell of its text, as the docking part's panels keep
// while it seats them, so the seam stays to drag back. A tree of splits, each dividing a
// Rect another gave, lays out a dock. Given a whole, as a desk's room, its ratio is of
// the whole, so every seam of the tree is a share of one Rect and a drag moves its own
// alone; the drag then stops a cell short of the nearest seam inside either half (F-366).
// Told to hide a half, it gives the other all of its Rect and keeps its ratio, so both
// showing again show where they were.
class Split final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string axis = node.param<std::string>("axis");
    check_word("axis", axis, {"x", "y"});
    _along = axis == "y" ? 1 : 0;
    _ratio = node.param<float>("ratio");
    if (!(_ratio >= 0.0f && _ratio <= 1.0f)) // NaN too
      throw std::runtime_error(
          std::format("param ratio = {}: a share from 0 to 1", _ratio));
    const std::string hides = node.param<std::string>(hides_param);
    check_word(hides_param, hides, {hides_none, half_ports[0], half_ports[1]});
    _ratio = _set = laid_ratio(_ratio, hides);
    _name = node.name();
    _view = node.view_name();
    _area = &node.input<VP_VIEW::Rect>(area_port);
    _first = &node.output<VP_VIEW::Rect>(half_ports[0]);
    _second = &node.output<VP_VIEW::Rect>(half_ports[1]);
    _rects = node.upload<VP_VIEW::Rect>("rects", backing);
    _font =
        node.connected(font_port) ? &node.input<VP_VIEW::Metrics>(font_port) : nullptr;
    _whole =
        node.connected(whole_port) ? &node.input<VP_VIEW::Rect>(whole_port) : nullptr;
  }

  void cook(VP::Cook &frame) override {
    for (const VP::Event &event : frame.input().events())
      follow(frame, event);
    const Halves split = halves(*_area, whole(), _along, _ratio);
    *_first = split.first;
    *_second = split.second;
    const VP_VIEW::Rect &seam = split.seam;
    const bool lit = _dragging || VP_VIEW::contains(seam, _pointer);
    const std::span<VP_VIEW::Rect> rects = frame.write(_rects, backing);
    // A dock inside another lies on the ground the outermost painted, the one whose area
    // is the whole: painted again, each filled its area once more a frame.
    const bool outermost =
        _area->offset == whole().offset && _area->extent == whole().extent;
    rects[0] = {.offset = _area->offset,
                .extent = outermost ? _area->extent : glm::uvec2(0),
                .role = VP_VIEW::role("background")};
    rects[1] = {.offset = seam.offset,
                .extent = seam.extent,
                .role = lit ? VP_VIEW::role("accent") : VP_VIEW::role("border")};
  }

  // In the order the events came, so a press is tested where the pointer was then.
  void follow(VP::Cook &frame, const VP::Event &event) {
    if (event.kind == VP::Event::Kind::pointer) {
      _pointer = event.at;
      if (_dragging)
        _ratio = kept(frame.view(), ratio_at(whole(), _along, _ratio, _pointer[_along]));
    } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
      if (event.down &&
          VP_VIEW::contains(halves(*_area, whole(), _along, _ratio).seam, _pointer))
        _dragging = true;
      else if (!event.down && std::exchange(_dragging, false))
        frame.commands().send_typed(
            std::format("{}: param set {} ratio {:.3f}", _view, _name, _ratio), {});
    } else if (event.kind == VP::Event::Kind::focus && !event.down &&
               std::exchange(_dragging, false)) {
      // The window lost the focus, and lets go of the button next, which nobody did:
      // the seam goes back where the press found it.
      _ratio = _set;
    }
  }

  // Its whole's room, the nearest seams inside its halves bounding the panels beside
  // its own; else its own halves, given a font, as before a desk counted in a whole.
  float kept(const VP::View &view, float ratio) const {
    const std::uint32_t cell = _font ? _font->font.cell[_along] : 0;
    if (_whole)
      return kept_beside(view,
                         _name,
                         *_area,
                         *_whole,
                         {.along = _along, .ratio = _ratio},
                         ratio,
                         cell,
                         cut_of);
    return _font ? kept_open(ratio, _area->extent[_along], cell) : ratio;
  }

  const VP_VIEW::Rect &whole() const {
    return _whole ? *_whole : *_area;
  }

  glm::length_t _along = 0; // 0 for x, 1 for y
  float _ratio = 0;         // the one it lays its halves out at
  float _set = 0;           // the one its param sets, which a drag starts from
  std::string _name;
  std::string _view; // the one it runs in, where its ratio is set
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Metrics *_font = nullptr; // none unless a connection gives it
  const VP_VIEW::Rect *_whole = nullptr;   // so too
  VP_VIEW::Rect *_first = nullptr;
  VP_VIEW::Rect *_second = nullptr;
  VP::Upload<VP_VIEW::Rect> _rects;
  glm::vec2 _pointer{}; // as the events so far left it
  bool _dragging = false;
};

} // namespace

VP_OPERATOR(Split);
