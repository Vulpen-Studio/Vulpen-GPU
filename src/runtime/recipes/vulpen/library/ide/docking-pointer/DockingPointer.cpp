#include "contracts/Pointed.h"
#include "contracts/Rect.h"
#include "contracts/Seats.h"
#include "runtime/Operator.h"
#include "shared/Halves.h"
#include "shared/Strip.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

// "And he saith unto them, Follow me, and I will make you fishers of men." Matthew 4:19

using VP_VIEW::edge_share;
using VP_VIEW::even;
using VP_VIEW::middle;
using VP_VIEW::Seated;
using VP_VIEW::sides;

// How far in from a panel's edges, as a share of it, a drop goes into it.
constexpr float middle_from = 0.25f;
// How near an edge of the docks' area, in rows of text, a drop goes beside the outermost
// dock, so beside every panel at that side, rather than beside the panel there.
constexpr std::uint32_t edge_rows = 2;
// How wide the line is, in pixels, that a drop into another panel's strip lights where
// the pointer is, between whose tabs those dropped go, as the strip's own line is.
constexpr std::int32_t into_width = 4;
// The pointer at rest over a mark this long, 0.8 s at the run's default 60 a second,
// counted in frames, so a replay shows it alike (C01), has the line a press there sends
// shown below the mark, as a strip's tabs show theirs.
constexpr std::uint64_t rest_frames = 48;

// Where a drag would drop the panel taken: the panel or the dock it goes beside or into,
// at which side, and the place it would take there.
struct Drop {
  std::string_view target;
  std::string_view side;
  VP_VIEW::Rect place{};
};

// The part of a place a panel dropped at a side takes, the share given, or all of it, as
// a drop into a panel's middle shares it.
VP_VIEW::Rect part_at(const VP_VIEW::Rect &area, std::string_view side, float share) {
  if (side == middle)
    return area;
  const glm::length_t along = side == "left" || side == "right" ? 0 : 1;
  const bool first = side == "left" || side == "top";
  const Halves split = halves(area, along, first ? share : 1.0f - share);
  return first ? split.first : split.second;
}

// Follows the pointer over the panels a docking part seats, from the seats that part
// hands it, and changes them only by the lines it sends, each as a person's, so undo
// takes it back as one step (RV11): a press on a strip grabs its panel, giving what it
// shows the keys, a drag past a few pixels takes it, and letting go on another panel
// moves it there, or near an edge of the docks' area beside every panel at that side; a
// press on a panel's close mark hides it, as its button does, and one on its plus adds a
// tab of its kind, as panel move into its own middle; the seam above the area, dragged
// and let go, hides the bar above it or shows it. A seam between panels pressed is the
// split's and the docking part's, and a press while that part's list shows only shuts
// the list. What it finds it hands the node drawing over the panels: where the pointer
// is, whether it holds the seam above the area, where the panel dragged would drop, and
// the mark it rests on with the line a press there sends.
class DockingPointer final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _seats = &node.input<VP_VIEW::Seats>("seats");
    _pointed = &node.output<VP_VIEW::Pointed>("pointed");
    _view = node.view_name();
  }

  void cook(VP::Cook &frame) override {
    // A node a line gave the pointer since it looked last: before this frame's input
    // when the line came before the docking part read it, else after. One given before
    // its own first look, as before a live build of this part, is over.
    const VP_VIEW::Grabbed &grab = _seats->grab;
    const bool given = _given && *_given < grab.count;
    _given = grab.count;
    if (given && grab.after < _seats->cooks)
      take(grab);
    for (const VP::Event &event : frame.input().events())
      follow(frame, event);
    if (given && grab.after >= _seats->cooks)
      take(grab);
    _pointed->at = _pointer;
    _pointed->parting = _dividing;
    const std::optional<Drop> drop = dropped();
    _pointed->drop = drop ? std::optional(drop->place) : std::nullopt;
    if (tip_at(frame))
      _pointed->tip = _tip;
    else
      _pointed->tip.clear();
    _pointed->tipped = _tipped;
  }

  // The pointer takes the panel holding a node, as a press on its strip would, and a
  // drop moves that node, so a project tab dragged off the menubar moves its desk.
  void take(const VP_VIEW::Grabbed &grab) {
    _grabbed = grab.panel;
    _gripped = grab.node;
    _splits = grab.splits;
    _dragging = true;
  }

  void follow(VP::Cook &frame, const VP::Event &event) {
    if (event.kind == VP::Event::Kind::pointer || event.kind == VP::Event::Kind::button)
      _moved_at = frame.index();
    if (event.kind == VP::Event::Kind::pointer) {
      _pointer = event.at;
      _dragging =
          _dragging || (!_grabbed.empty() && glm::distance(_pointer, _from) > drag_from);
    } else if (event.kind == VP::Event::Kind::button && event.down && _seats->listing) {
      // While the list shows, a press only shuts it, as a menu's does: a pick on it is
      // its hit's, and presses no mark, seam or strip of a panel under it.
    } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
      if (event.down)
        press(frame);
      else if (_dividing)
        let_go_divider(frame);
      else
        let_go(frame);
    } else if (event.kind == VP::Event::Kind::focus && !event.down) {
      drop_none();
    }
  }

  // The window lost the focus, and lets go of the button next, which nobody did: what
  // was dragged stays where it was, as when the desk switches.
  void drop_none() {
    _grabbed.clear();
    _gripped.clear();
    _dragging = false;
    _dividing = false;
  }

  // What a press does by what it takes. Each line is written whole before it is sent,
  // as the line it sends may seat the panels anew.
  void press(VP::Cook &frame) {
    using On = VP_VIEW::Pressed::On;
    const VP_VIEW::Pressed pressed = VP_VIEW::pressed(*_seats, _pointer);
    _grabbed.clear();
    if (pressed.on == On::parting) {
      _dividing = true;
    } else if (pressed.on == On::close || pressed.on == On::plus) {
      mark_line(_tip, _seats->seated[pressed.at], pressed.on == On::close);
      frame.commands().send_typed(_tip, {});
    } else if (pressed.on != On::seam) {
      _gripped.clear();
      _splits = false;
      _from = _pointer;
      if (pressed.on != On::strip)
        return;
      const Seated &seated = _seats->seated[pressed.at];
      _grabbed = seated.panel;
      _splits = seated.splits;
      if (!seated.reader.empty())
        frame.commands().send(std::format("{}: focus {}", _view, seated.reader));
    }
  }

  // The button let go drops the panel dragged where the drag shows it would go.
  void let_go(VP::Cook &frame) {
    const std::optional<Drop> drop = dropped();
    const std::string line = drop ? std::format("{}: panel move {} {} {}",
                                                _view,
                                                _gripped.empty() ? _grabbed : _gripped,
                                                drop->target,
                                                drop->side)
                                  : std::string();
    _grabbed.clear();
    _gripped.clear();
    _dragging = false;
    if (!line.empty())
      frame.commands().send_typed(line, {});
  }

  // Let go above the middle of the strip shown, the bar hides; below it, it shows.
  void let_go_divider(VP::Cook &frame) {
    _dividing = false;
    const VP_VIEW::Parting &parting = _seats->parting;
    if (parting.bar.empty())
      return;
    const std::int32_t top = parting.seam.offset.y - parting.strip;
    const std::uint32_t wanted =
        _pointer.y < static_cast<float>(top + parting.shown / 2) ? 0 : parting.shown_rows;
    if (wanted != parting.rows)
      frame.commands().send_typed(
          std::format("{}: param set {} size {}", _view, parting.bar, wanted), {});
  }

  // The line a press on a panel's close mark sends, or on its plus, written into line,
  // so a tip reuses its room each frame (CPP10).
  void mark_line(std::string &line, const Seated &seated, bool closes) const {
    line.clear();
    if (closes)
      std::format_to(std::back_inserter(line), "{}: panel hide {}", _view, seated.panel);
    else
      std::format_to(std::back_inserter(line),
                     "{}: panel move {} {} {}",
                     _view,
                     seated.panel,
                     seated.panel,
                     middle);
  }

  // With the pointer at rest over a mark, rest_frames since it last moved or pressed, the
  // line a press there sends, in _tip, and that mark. Whether it rests on one.
  bool tip_at(VP::Cook &frame) {
    if (!_moved_at || frame.index() < *_moved_at + rest_frames || _dragging || _dividing)
      return false;
    for (const Seated &seated : _seats->seated)
      for (const bool closes : {true, false}) {
        const VP_VIEW::Rect &mark = closes ? seated.close : seated.plus;
        if (mark.extent.x == 0 || !VP_VIEW::contains(mark, _pointer))
          continue;
        mark_line(_tip, seated, closes);
        _tipped = mark;
        return true;
      }
    return false;
  }

  // Where a drag would drop the panel taken: near an edge of the docks' area, beside the
  // outermost dock, so beside every panel at that side, in edge_share of the room; else
  // on the panel under the pointer, by the edge of it the pointer is nearest, in half its
  // place; onto itself only at an edge, of a panel that splits there, but never on its
  // own strip, where a tab dragged moves among the others; into another's middle only
  // one of its kind, as panel move refuses the rest, and into its strip too, where its
  // hit puts the tabs that come between the two the pointer is between; over the middle
  // of another kind's it goes beside that panel, at the edge the pointer is nearest, so
  // the middle, where a drag aims, shows where the drop goes too. A tab grabbed
  // outside the area, as a project tab, let go there again, as along the menubar, drops
  // nowhere.
  std::optional<Drop> dropped() const {
    const std::vector<Seated> &seated = _seats->seated;
    const auto grabbed = std::ranges::find(seated, _grabbed, &Seated::panel);
    if (!_dragging || grabbed == seated.end() ||
        (!_gripped.empty() && _pointer.y < static_cast<float>(_seats->area.offset.y)))
      return std::nullopt;
    if (const std::optional<std::string_view> side = edge_near())
      return Drop{.target = _seats->outermost,
                  .side = *side,
                  .place = part_at(_seats->area, *side, edge_share)};
    for (const Seated &each : seated) {
      const VP_VIEW::Rect &area = each.area;
      if (!VP_VIEW::contains(area, _pointer))
        continue;
      if (each.panel != _grabbed && each.kind == grabbed->kind &&
          VP_VIEW::contains(each.strip, _pointer))
        return Drop{.target = each.panel, .side = middle, .place = into_at(each.strip)};
      const glm::vec2 in = (_pointer - glm::vec2(area.offset)) / glm::vec2(area.extent);
      const std::array<float, 4> near{in.x, 1.0f - in.x, in.y, 1.0f - in.y};
      const auto nearest = std::ranges::min_element(near);
      const std::string_view side = *nearest > middle_from && each.kind == grabbed->kind
                                        ? middle
                                        : sides[nearest - near.begin()];
      if (each.panel == _grabbed &&
          (!_splits || side == middle || VP_VIEW::contains(each.strip, _pointer)))
        return std::nullopt;
      return Drop{.target = each.panel, .side = side, .place = part_at(area, side, even)};
    }
    return std::nullopt;
  }

  // The line at the pointer across a strip, kept inside it.
  VP_VIEW::Rect into_at(const VP_VIEW::Rect &strip) const {
    const std::int32_t last =
        strip.offset.x + static_cast<std::int32_t>(strip.extent.x) - into_width;
    return {.offset = {std::clamp(static_cast<std::int32_t>(_pointer.x) - into_width / 2,
                                  strip.offset.x,
                                  std::max(last, strip.offset.x)),
                       strip.offset.y},
            .extent = {static_cast<std::uint32_t>(into_width), strip.extent.y}};
  }

  // The edge of the docks' area the pointer is within edge_rows of, the nearest: inside
  // the area, or at its top over the bar above it too, as that bar's top is the window's;
  // none over a panel's strip, where a drop goes beside or into that panel, and none
  // without an outermost dock.
  std::optional<std::string_view> edge_near() const {
    const VP_VIEW::Rect &area = _seats->area;
    const std::uint32_t band = edge_rows * _seats->cell.y;
    VP_VIEW::Rect reach = area;
    reach.offset.y -= static_cast<std::int32_t>(band);
    reach.extent.y += band;
    const auto on_strip = [&](const Seated &seated) {
      return VP_VIEW::contains(seated.strip, _pointer);
    };
    if (_seats->outermost.empty() || !VP_VIEW::contains(reach, _pointer) ||
        std::ranges::any_of(_seats->seated, on_strip))
      return std::nullopt;
    const glm::vec2 low = _pointer - glm::vec2(area.offset);
    const glm::vec2 high = glm::vec2(area.extent) - low;
    const std::array<float, 4> near{low.x, high.x, low.y, high.y};
    const auto nearest = std::ranges::min_element(near);
    if (*nearest >= static_cast<float>(band))
      return std::nullopt;
    return sides[nearest - near.begin()];
  }

  const VP_VIEW::Seats *_seats = nullptr;
  VP_VIEW::Pointed *_pointed = nullptr;
  std::string _view;
  glm::vec2 _pointer{};
  // The frame the pointer last moved or pressed in, which a mark's tip waits from; and
  // the line that tip shows, with its mark.
  std::optional<std::uint64_t> _moved_at;
  std::string _tip;
  VP_VIEW::Rect _tipped{};
  bool _dividing = false; // the seam above the area was pressed, and is not let go yet
  glm::vec2 _from{};      // where the press that grabbed a panel was
  // The panel a press on its strip took, and the node of it a line gave the pointer in
  // its place, which a drop then moves; empty for none.
  std::string _grabbed;
  std::string _gripped;
  bool _splits = false;   // it holds several, so a drop on itself splits it
  bool _dragging = false; // it went far enough from the press to drag
  // How many lines gave it a node as it looked last; none before its first look.
  std::optional<std::uint64_t> _given;
};

} // namespace

VP_OPERATOR(DockingPointer);
