#pragma once

#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Presented.h"
#include "Boxes.h"
#include "Code.h"
#include "Eye.h"
#include "Layout.h"
#include "Level.h"
#include "Panes.h"
#include "Stateless.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: where what the graph shows lies
// on screen, and what lies under a point there.
namespace {

// "And Jesus said unto him, Receive thy sight: thy faith hath saved thee." Luke 18:42

// The box under a point, and the corner of it the point is on, if any.
struct Under {
  std::size_t box = no_box;
  std::optional<glm::bvec2> corner;
  bool divider = false; // the divider over its preview
};

// The level as the eye shows it in the area, a borrowed look at each, which holds nothing
// of its own. A point and a place on screen are in pixels from the window's top left, and
// a box is its place in the level, no_box for none.
class Sight {
public:
  Sight(const VP_VIEW::Rect &area, const Eye &eye, const Level &level, const Panes &panes)
      : _area(area), _eye(eye), _level(level), _panes(panes) {}

  // Where a place of the graph shows this frame.
  glm::vec2 on_screen(glm::vec2 at) const {
    return glm::vec2(_area.offset) + _eye.look().on_screen(at);
  }

  // Where a box shows, past the area too.
  VP_VIEW::Rect box(std::size_t at) const {
    const Placed &placed = _level.placed(at);
    return between(on_screen(glm::vec2(placed.at)),
                   on_screen(glm::vec2(placed.at + glm::ivec2(placed.extent))),
                   0);
  }

  // The middle of a box's port row, at its left edge or its right.
  glm::vec2 port(std::size_t box, std::size_t row, bool right) const {
    const Placed &placed = _level.placed(box);
    const float across = right ? static_cast<float>(placed.extent.x) : 0.0f;
    return on_screen(glm::vec2(placed.at) +
                     glm::vec2(across, _level.layout().row_in(box, row, _level.cell())));
  }

  // Halfway across a box, where its port rows' left half ends.
  float middle(std::size_t at) const {
    const Placed &placed = _level.placed(at);
    return on_screen(glm::vec2(placed.at)).x +
           static_cast<float>(placed.extent.x) * _eye.zoom() / 2.0f;
  }

  // The part of a box under the divider below its rows, or right under its name for one
  // with no rows, inside its border, on screen, where its preview shows; none tall for a
  // box showing none.
  VP_VIEW::Rect pane(std::size_t at) const {
    const Placed &placed = _level.placed(at);
    const float width = static_cast<float>(
        _level.selected(_level.box(at).name) ? selected_width : border_width);
    const glm::vec2 from = on_screen(glm::vec2(placed.at));
    const glm::vec2 to = on_screen(glm::vec2(placed.at + glm::ivec2(placed.extent)));
    const float top = divider(at) + static_cast<float>(placed.divided ? border_width : 0);
    return between({from.x + width, std::min(top, to.y - width)},
                   {to.x - width, to.y - width},
                   VP_VIEW::role("panel"));
  }

  // Where the divider over a box's preview starts, on screen: where its rows end.
  float divider(std::size_t at) const {
    const Placed &placed = _level.placed(at);
    return on_screen(glm::vec2(placed.at) +
                     glm::vec2(0.0f, static_cast<float>(placed.split)))
        .y;
  }

  // The interact toggle at the right end of the band of a box's name, square, centered in
  // the band: on a node's box showing an image; none on any other, or one too far out to
  // press.
  std::optional<VP_VIEW::Rect> toggle(std::size_t at) const {
    if (at >= _level.size() || !_level.box(at).opens.empty() ||
        !_panes.image_in(_level.box(at)))
      return std::nullopt;
    const Placed &placed = _level.placed(at);
    const float width = static_cast<float>(
        _level.selected(_level.box(at).name) ? selected_width : border_width);
    const glm::vec2 from = on_screen(glm::vec2(placed.at));
    const float right = on_screen(glm::vec2(placed.at + glm::ivec2(placed.extent))).x;
    const float band =
        static_cast<float>(pad + static_cast<std::int32_t>(_level.cell().y)) *
        _eye.zoom();
    const float side = std::round(band * toggle_size);
    if (side < toggle_least)
      return std::nullopt;
    const glm::vec2 high(right - width - (band - side) / 2.0f,
                         from.y + (band + side) / 2.0f);
    return between(high - side, high, VP_VIEW::role("accent"));
  }

  // The row naming what a box's preview shows, which a green arrow points at, and
  // whether it is on the right, as a port written is: the port of the image its own node
  // makes, the row of the node inside it whose image or file shows, or the row of its own
  // file showing; or its name's, where that row does not show, as one past the rows the
  // box has room for. None for a box showing no preview.
  std::optional<std::pair<std::size_t, bool>> marked(std::size_t at) const {
    const Box &box = _level.box(at);
    const Placed &placed = _level.placed(at);
    if (placed.split >= static_cast<std::int32_t>(placed.extent.y))
      return std::nullopt;
    const std::span<const BoxRow> rows = _level.rows(at);
    // The row of a node inside the box holding a node.
    const auto inner = [&](std::string_view node) -> std::optional<std::size_t> {
      for (std::size_t row = 0; row < rows.size(); ++row)
        if (!rows[row].node.empty() && VP::within(node, rows[row].node))
          return row;
      return std::nullopt;
    };
    std::optional<std::pair<std::size_t, bool>> found;
    if (const std::string *const entry = _panes.entry_in(_level.box(at))) {
      const std::string_view node = _panes.node_of(*entry);
      if (node != box.name && box.opens.empty()) {
        if (const std::optional<std::size_t> row = inner(node))
          found = std::pair{*row, false};
      } else if (entry->find('/') == std::string::npos) {
        const std::string_view port = std::string_view(*entry).substr(node.size() + 1);
        for (std::size_t row = 0; row < box.ports && !found; ++row)
          if (rows[row].written == port)
            found = std::pair{row, true};
      } else {
        // A file's row, a lone stage drawn alone's too, as its rows would be.
        const std::string_view file = file_entry(*entry).first;
        const std::string_view name = file.substr(file.rfind('/') + 1);
        for (std::size_t row = box.ports; row < rows.size() && !found; ++row)
          if (rows[row].node.empty() && !rows[row].opens.empty() &&
              rows[row].text == name)
            found = std::pair{row, false};
      }
    }
    if (!found)
      return std::pair{title_row, false};
    const std::size_t listed_end = placed.list_from + placed.listed;
    const bool cut =
        found->first >= listed_end && found->first < listed_end + placed.more;
    if (cut || Layout::slot_of(placed, found->first) >= Layout::shown_rows(placed))
      return std::pair{title_row, false};
    return found;
  }

  // The box drawn last over a point, or none, for the ground.
  std::size_t hit(glm::vec2 at) const {
    for (std::size_t drawn = _level.order().size(); drawn-- > 0;)
      if (const std::size_t box = _level.order()[drawn];
          box < _level.placed().size() &&
          VP_VIEW::contains(cut(this->box(box), _area), at))
        return box;
    return no_box;
  }

  // A corner of a box, its own or where the box drawn over the others lies, or none: from
  // a little outside the box's edges to a little in from them.
  Under under(glm::vec2 point) const {
    if (!inside(_area, point))
      return {};
    for (std::size_t drawn = _level.order().size(); drawn-- > 0;) {
      const std::size_t at = _level.order()[drawn];
      if (at >= _level.placed().size())
        continue;
      const VP_VIEW::Rect shown = box(at);
      const glm::vec2 low(shown.offset);
      const glm::vec2 high = low + glm::vec2(shown.extent);
      const float reach = corner_in(shown, corner_reach);
      const bool left = point.x < low.x + reach;
      const bool top = point.y < low.y + reach;
      const bool near = point.x >= low.x - corner_out && point.x < high.x + corner_out &&
                        point.y >= low.y - corner_out && point.y < high.y + corner_out;
      if (near && (left || point.x >= high.x - reach) &&
          (top || point.y >= high.y - reach))
        return {at, glm::bvec2(left, top)};
      if (const Placed &placed = _level.placed(at);
          placed.divided && point.x >= low.x && point.x < high.x &&
          std::abs(point.y - divider(at)) <= divider_reach)
        return {.box = at, .corner = std::nullopt, .divider = true};
      if (VP_VIEW::contains(cut(box(at), _area), point))
        return {at, std::nullopt};
    }
    return {};
  }

  // The box whose interact toggle is at a point, of the box drawn over the others there;
  // none for none.
  std::size_t toggle_under(glm::vec2 point) const {
    const std::size_t at = under(point).box;
    const std::optional<VP_VIEW::Rect> square = toggle(at);
    return square && VP_VIEW::contains(*square, point) ? at : no_box;
  }

  // The box drawn over the others at a point whose image shows there, behind its rows;
  // none for none.
  std::size_t image_under(glm::vec2 point) const {
    const std::size_t at = hit(point);
    if (at == no_box || !_panes.image_in(_level.box(at)))
      return no_box;
    return VP_VIEW::contains(cut(pane(at), _area), point) ? at : no_box;
  }

  // The box drawn over the others at a point that lists the lines of a file, which
  // control with the wheel scrolls; none for none.
  std::size_t lines_under(glm::vec2 point) const {
    const std::size_t at = hit(point);
    return at != no_box && _level.box(at).lines ? at : no_box;
  }

  // The row of a box under a point, among its rows; title_row for its name's, more_row
  // for the row standing for those it lists past what shows, and one past them below
  // them.
  std::size_t row_under(std::size_t at, glm::vec2 point) const {
    const Placed &placed = _level.placed(at);
    if (placed.split < static_cast<std::int32_t>(placed.extent.y) &&
        point.y >= divider(at))
      return _level.box(at).rows; // its preview, past its rows
    const float slot = ((point.y - on_screen(glm::vec2(placed.at)).y) / _eye.zoom() -
                        static_cast<float>(pad)) /
                           static_cast<float>(_level.cell().y) -
                       1.0f;
    if (slot < 0.0f)
      return title_row;
    const auto shown = static_cast<std::size_t>(slot);
    return shown < Layout::shown_rows(placed) ? Layout::row_at(placed, shown)
                                              : _level.box(at).rows;
  }

  // Whether a point is on a row's text: from the box's left edge to its last letter
  // and a cell past it, as wide as the row draws it at zoom 1.
  bool on_text(std::size_t at, std::string_view text, glm::vec2 point) const {
    const float from = on_screen(glm::vec2(_level.placed(at).at)).x;
    return (point.x - from) / _eye.zoom() <=
           static_cast<float>((name_margin + text.size() + 1) * _level.cell().x);
  }

private:
  const VP_VIEW::Rect &_area;
  const Eye &_eye;
  const Level &_level;
  const Panes &_panes;
};

} // namespace
