#include "contracts/Font.h"
#include "contracts/Item.h"
#include "contracts/Label.h"
#include "contracts/Palette.h"
#include "contracts/Rect.h"
#include "runtime/Operator.h"
#include "shared/Labels.h"
#include "shared/Params.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Saying with a loud voice, Worthy is the Lamb that was slain to receive power, and
// riches, and wisdom, and strength, and honour, and glory, and blessing." Revelation 5:12

constexpr std::uint32_t row_room = VP_VIEW::list_rows; // Items shown at most
constexpr std::uint32_t character_room = 4096;         // their labels together
constexpr std::int32_t margin = 3; // between a column's rows and its frame
constexpr std::int32_t frame_width = 1;
constexpr std::int32_t gap = 2; // between Items side by side, where the ground shows
constexpr std::uint32_t mark_cells = 2;     // a close mark's: a blank, then the mark
constexpr std::string_view mark_text = "x"; // which the font draws, as ASCII
// Cells a tab's label shows at most, the rest cut at its start, so a strip of long names
// shows several; the pointer over one cut shows it whole below the tab.
constexpr std::size_t tab_cells = 24;
constexpr std::int32_t padding_cells = 2; // a tab's, a cell either side of its label
constexpr float wheel_cells = 4.0f;       // a strip scrolls across a step of the wheel
// A press on a stuck tab flashes it in the error's color, fading back to its own over
// half a second at the run's default 60 a second: frames, as the caret counts its blink,
// so a replay draws it alike (C01).
constexpr std::uint64_t flash_frames = 30;
// The pointer at rest over a strip's Item this long, 0.8 s at the run's default 60 a
// second, counted in frames as a flash is, shows the line a press there sends, or its
// close mark's over that, as the menus show terminal words.
constexpr std::uint64_t rest_frames = 48;
// Where a strip's tip shows: below it; above it, as a bar along a panel's bottom has it,
// over what the panel shows; or below it, handed out as tip and tip-place for a tooltip
// to draw, which its host lists after all the tip may cover.
enum class Tip : std::uint8_t { below, above, out };
// Behind a column, a frame and the fill inside it, so it reads as raised over what it
// covers, the rows within the current Item, the row under the pointer, with hover=yes,
// and the current Item's row, so the menu open reads apart. Behind a row, its ground,
// then a Rect an Item, so each reads as a tab on a bar, and a tab's whole label in a
// frame and a fill of its own; and with edge=yes, an edge along the top of each current
// one.
constexpr std::uint32_t frame_and_fill = 2;
constexpr std::uint32_t rect_room = 1 + 2 * row_room + frame_and_fill;
// With edge=yes, a strip's current Item that does not toggle, as a menubar button whose
// panel shows or a graph's layer button on, has a line this many pixels tall along its
// top, in its role or the accent's, so the ones on stand apart from their neighbours at a
// glance; a panel's tabs have none, as the frame round the panel runs close above them.
constexpr std::uint32_t edge_width = 4;
// How much of the fill shows through the row under the pointer, the current row's color
// over it, so it reads fainter than the current row.
constexpr float hover_clear = 0.65f;
// And through a row within the current one, fainter still, so it never reads as the
// pointer's.
constexpr float within_clear = 0.8f;
// A label and a mark an Item, and a tip.
constexpr std::uint32_t label_room = 2 * row_room + 1;

VP_VIEW::Rect grown(const VP_VIEW::Rect &rect, std::int32_t by, std::uint32_t role) {
  return {.offset = rect.offset - by,
          .extent = rect.extent + glm::uvec2(static_cast<std::uint32_t>(2 * by)),
          .role = role};
}

std::int32_t right_of(const VP_VIEW::Rect &rect) {
  return rect.offset.x + static_cast<std::int32_t>(rect.extent.x);
}

// What of a Rect lies across a strip, as tall as it is; none outside it.
VP_VIEW::Rect within(VP_VIEW::Rect rect, const VP_VIEW::Rect &strip) {
  const std::int32_t from = std::max(rect.offset.x, strip.offset.x);
  const std::int32_t to = std::min(right_of(rect), right_of(strip));
  rect.offset.x = from;
  rect.extent = to > from
                    ? glm::uvec2(static_cast<std::uint32_t>(to - from), rect.extent.y)
                    : glm::uvec2(0);
  return rect;
}

// Lays out the Items it is handed in its place: stacked in a framed column, a row each,
// or with axis x side by side, as tabs. With drop = below or right, the column opens
// beside its place instead, as a menu does. It hands on where each Item and its close
// mark show, so hit finds the one pressed, and where the current one shows, so what it
// opens shows below it. Tab strips, menus and tips are all this part, so none of them
// places its entries itself.
class List final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string axis = node.param<std::string>("axis");
    check_word("axis", axis, {"x", "y"});
    _side_by_side = axis == "x";
    const std::string drop = node.param<std::string>("drop");
    check_word("drop", drop, {"no", "below", "right"});
    _drop = drop == "below" ? Drop::below : drop == "right" ? Drop::right : Drop::no;
    const std::string hover = node.param<std::string>("hover");
    check_word("hover", hover, {"yes", "no"});
    _hover = hover == "yes";
    const std::string edge = node.param<std::string>("edge");
    check_word("edge", edge, {"yes", "no"});
    _edge = edge == "yes";
    const std::string framed = node.param<std::string>("frame");
    check_word("frame", framed, {"yes", "no"});
    _framed = framed == "yes";
    const std::string tip = node.param<std::string>("tip");
    check_word("tip", tip, {"below", "above", "out"});
    _tip_side = tip == "above" ? Tip::above : tip == "out" ? Tip::out : Tip::below;
    _end = node.param<std::uint32_t>("end");
    _items = &node.input<VP_VIEW::Items>("items");
    _place = &node.input<VP_VIEW::Rect>("place");
    _font = &node.input<VP_VIEW::Metrics>("font");
    _rects = node.upload<VP_VIEW::Rect>("rects", rect_room);
    _labels = node.upload<VP_VIEW::Label>("labels", label_room);
    _characters = node.upload<VP_VIEW::Character>("characters", character_room);
    _shown = &node.output<VP_VIEW::Rects>("shown");
    _shown->reserve(row_room); // so a frame never grows it (CPP10)
    _marks = &node.output<VP_VIEW::Rects>("marks");
    _marks->reserve(row_room);
    _current = &node.output<VP_VIEW::Rect>("current");
    _tip_out = &node.output<VP_VIEW::Items>("tip");
    _tip_place = &node.output<VP_VIEW::Rect>("tip-place");
    _laid.reserve(row_room);
  }

  void cook(VP::Cook &frame) override {
    const glm::uvec2 cell = _font->font.cell;
    _shown->clear();
    _marks->clear();
    _tip.reset();
    const VP_VIEW::Rect place =
        _drop == Drop::no ? *_place : dropped(cell, frame.resolution());
    if (cell.x != 0 && cell.y != 0) {
      if (_side_by_side)
        side_by_side(frame, place, cell);
      else
        stacked(place, cell);
    }
    *_current = {};
    for (std::size_t at = 0; at < _shown->size(); ++at)
      if ((*_items)[at].current)
        *_current = (*_shown)[at];
    hand_tip();
    back(frame, place);
    write_labels(frame, cell);
  }

  // Below the place, from its left edge, its frame under the place's bottom edge, as wide
  // as the widest label, or the place; or beside it, its first row level with the place's
  // top, its frame on the last column of the frame of the column the place is a row of.
  // As tall as the Items, moved in to stay inside the window; none while the place is
  // empty, as a menu shut.
  VP_VIEW::Rect dropped(glm::uvec2 cell, glm::uvec2 window) {
    const VP_VIEW::Rect &place = *_place;
    _joined = 0;
    if (place.extent.x == 0 || _items->empty())
      return {};
    std::size_t widest = 0;
    for (const VP_VIEW::Item &item : *_items)
      widest = std::max(widest, item.label.size());
    constexpr std::int32_t edge = margin + frame_width;
    const auto rows = static_cast<std::uint32_t>(
        std::min(_items->size(), static_cast<std::size_t>(row_room)));
    const bool below = _drop == Drop::below;
    const glm::uvec2 extent(
        std::max(static_cast<std::uint32_t>(widest) * cell.x,
                 below ? place.extent.x - std::min(place.extent.x, 2u * edge) : 0u),
        rows * cell.y);
    const glm::ivec2 most = glm::ivec2(window) - glm::ivec2(extent) - edge;
    if (below) {
      const glm::ivec2 from(edge, static_cast<std::int32_t>(place.extent.y) + edge);
      return {.offset = glm::max(glm::min(place.offset + from, most), glm::ivec2(edge)),
              .extent = extent};
    }
    constexpr std::int32_t beside = 2 * edge - frame_width;
    const std::int32_t right =
        place.offset.x + static_cast<std::int32_t>(place.extent.x) + beside;
    _joined = right <= most.x ? 1 : -1;
    const std::int32_t x =
        _joined > 0 ? right
                    : place.offset.x - beside - static_cast<std::int32_t>(extent.x);
    return {.offset = {x, std::clamp(place.offset.y, edge, std::max(most.y, edge))},
            .extent = extent};
  }

  // A row each, from the place's top, as many as it holds.
  void stacked(const VP_VIEW::Rect &place, glm::uvec2 cell) {
    const std::uint32_t rows = std::min(
        {static_cast<std::uint32_t>(_items->size()), place.extent.y / cell.y, row_room});
    for (std::uint32_t row = 0; row < rows; ++row) {
      const auto down = static_cast<std::int32_t>(row * cell.y);
      _shown->push_back({.offset = place.offset + glm::ivec2(0, down),
                         .extent = {place.extent.x, cell.y}});
    }
  }

  // The tabs from the strip's left, as far as it is scrolled, each as tall as the place
  // and as wide as its label, up to tab_cells, and its close mark, with a cell either
  // side; the strip is the place but its end cells. What lies outside the strip is cut,
  // a tab wholly outside it showing nowhere, and its mark only whole. The pointer over a
  // tab whose label is cut shows it whole, and at rest the line a press there sends. An
  // Item with no label is a divider, a line in a cell of its own; Items that toggle, side
  // by side, join with no gap between them.
  // The first Item marked end, and those after it, stand at the strip's right, the rest
  // scrolling in what they leave.
  void side_by_side(VP::Cook &frame, const VP_VIEW::Rect &place, glm::uvec2 cell) {
    if (place.extent.y < cell.y)
      return;
    const auto across = static_cast<std::int32_t>(cell.x);
    VP_VIEW::Rect strip = place;
    strip.extent.x -= std::min(strip.extent.x, _end * cell.x);
    _laid.clear();
    std::int32_t reach = 0;
    std::optional<std::size_t> current;
    const auto ends = std::ranges::find(*_items, true, &VP_VIEW::Item::end);
    const auto tail = static_cast<std::size_t>(ends - _items->begin());
    std::int32_t tail_from = 0;
    for (std::size_t at = 0; at < _items->size() && _laid.size() < row_room; ++at) {
      const VP_VIEW::Item &item = (*_items)[at];
      if (at == tail)
        tail_from = reach;
      if (item.label.empty()) {
        _laid.push_back(
            {.offset = {reach + across / 2, place.offset.y + margin},
             .extent = {static_cast<std::uint32_t>(frame_width),
                        place.extent.y - static_cast<std::uint32_t>(2 * margin)},
             .role = VP_VIEW::role("border")});
        reach += across + gap;
        continue;
      }
      const std::size_t cells =
          std::min(item.label.size(), tab_cells) + (item.close.empty() ? 0 : mark_cells);
      const std::int32_t pads =
          padding_cells - (joins(at) ? 1 : 0) - (joins(at + 1) ? 1 : 0);
      const auto wide = (static_cast<std::int32_t>(cells) + pads) * across;
      if (item.current && at < tail)
        current = _laid.size();
      if (joins(at) ||
          (item.toggles && at > 0 && at != tail && (*_items)[at - 1].toggles))
        reach -= gap;
      _laid.push_back({.offset = {reach, place.offset.y},
                       .extent = {static_cast<std::uint32_t>(wide), place.extent.y},
                       .role = fill_of(item)});
      reach += wide + gap;
    }
    if (tail >= _laid.size())
      tail_from = reach;
    // What the end's tabs leave, which the others scroll in.
    const std::int32_t tail_wide = std::min(std::max(reach - tail_from - gap, 0),
                                            static_cast<std::int32_t>(strip.extent.x));
    VP_VIEW::Rect head = strip;
    head.extent.x -=
        static_cast<std::uint32_t>(std::min(tail_wide + (tail_wide > 0 ? gap : 0),
                                            static_cast<std::int32_t>(strip.extent.x)));
    scroll(frame, head, std::max(tail_from - gap, 0), current, across);
    const auto shift = head.offset.x - static_cast<std::int32_t>(std::lround(_pan));
    const std::int32_t tail_shift = right_of(strip) - tail_wide - tail_from;
    std::optional<std::size_t> pointed;
    for (std::size_t at = 0; at < _laid.size(); ++at) {
      VP_VIEW::Rect &tab = _laid[at];
      tab.offset.x += at < tail ? shift : tail_shift;
      _shown->push_back(within(tab, at < tail ? head : strip));
      // The mark's cell is the last before the tab's right padding.
      const VP_VIEW::Rect mark{
          .offset = {right_of(tab) - (joins(at + 1) ? 1 : 2) * across, tab.offset.y},
          .extent = {cell.x, place.extent.y}};
      const VP_VIEW::Item &item = (*_items)[at];
      _marks->push_back(item.close.empty() ||
                                within(mark, at < tail ? head : strip).extent !=
                                    mark.extent
                            ? VP_VIEW::Rect{}
                            : mark);
      if (!VP_VIEW::contains(_shown->back(), _pointer))
        continue;
      const std::string &line =
          VP_VIEW::contains(_marks->back(), _pointer) ? item.close : item.command;
      pointed = at;
      const bool resting =
          _moved_at && frame.index() >= *_moved_at + rest_frames && !line.empty();
      if ((resting || item.label.size() > tab_cells) && _quiet != at) {
        _tip = at;
        _tip_text = resting ? std::string_view(line) : std::string_view(item.label);
        _tip_row =
            tip_row(tab, _tip_text.size(), cell, place, frame.resolution(), _tip_side);
      }
    }
    // A tab pressed shows no tip until the pointer leaves it, as what the press opened,
    // as a menubar button's list, may drop where the tip would.
    if (_quiet != pointed)
      _quiet.reset();
    if (const std::optional<glm::vec2> pressed = std::exchange(_pressed, std::nullopt))
      for (std::size_t at = 0; at < _shown->size(); ++at) {
        if (!VP_VIEW::contains((*_shown)[at], *pressed))
          continue;
        _quiet = at;
        if ((*_items)[at].stuck)
          _flash = Flash{.tab = at, .from = frame.index()};
      }
  }

  // Whether an Item goes on from the one before it as one tab, its label right after.
  bool joins(std::size_t at) const {
    return at > 0 && at < _items->size() && (*_items)[at].joined;
  }

  // A tab's fill: for one that toggles, the accent's while it is on, or the role it
  // names, so the one on of the two reads apart; for any other current one the content's
  // color, so it joins the content it names, as a button lit does, whose label may carry
  // a role too; the panel's for any off.
  static std::uint32_t fill_of(const VP_VIEW::Item &item) {
    if (item.toggles && item.current)
      return item.role.value_or(VP_VIEW::role("accent"));
    return item.current ? VP_VIEW::role("background") : VP_VIEW::role("panel");
  }

  // A tab's label: in the background's color over the accent or the role of one on,
  // muted on one off of those that toggle; of a button whose label carries a role, in it
  // while current, so it reads as what it lights; any other as text while current; and
  // muted while not, so one on reads apart from those off beside it.
  static std::uint32_t text_of(const VP_VIEW::Item &item) {
    if (item.role && !item.toggles)
      return item.current ? *item.role : VP_VIEW::role("muted");
    if (item.role)
      return item.current ? VP_VIEW::role("background") : *item.role;
    if (!item.toggles)
      return item.current ? VP_VIEW::role("text") : VP_VIEW::role("muted");
    return item.current ? VP_VIEW::role("background") : VP_VIEW::role("muted");
  }

  // Below the tab, or above it, as long as its text, from where the label starts, moved
  // in to keep its frame inside the place and the window.
  static VP_VIEW::Rect tip_row(const VP_VIEW::Rect &tab,
                               std::size_t length,
                               glm::uvec2 cell,
                               const VP_VIEW::Rect &place,
                               glm::uvec2 window,
                               Tip side) {
    constexpr std::int32_t edge = margin + frame_width;
    const auto wide = static_cast<std::int32_t>(length * cell.x);
    const std::int32_t most =
        std::min(right_of(place), static_cast<std::int32_t>(window.x)) - edge - wide;
    const std::int32_t x =
        std::max(std::min(tab.offset.x + static_cast<std::int32_t>(cell.x), most),
                 place.offset.x + edge);
    const std::int32_t y =
        side == Tip::above
            ? tab.offset.y - edge - static_cast<std::int32_t>(cell.y)
            : tab.offset.y + static_cast<std::int32_t>(tab.extent.y) + edge;
    return {.offset = {x, y}, .extent = {static_cast<std::uint32_t>(wide), cell.y}};
  }

  // A tip handed out, for a tooltip to draw: its text as one row, and where it shows;
  // none while there is none, or while this list draws its own. The row's text keeps its
  // room from frame to frame, so a tip that stays allocates nothing (CPP10).
  void hand_tip() {
    if (_tip_side != Tip::out || !_tip) {
      _tip_out->clear();
      *_tip_place = {};
      return;
    }
    if (_tip_out->empty())
      _tip_out->emplace_back();
    _tip_out->front().label.assign(_tip_text);
    *_tip_place = _tip_row;
  }

  // Whether this list draws a tip itself.
  bool draws_tip() const {
    return _tip && _tip_side != Tip::out;
  }

  // As the wheel turns over the strip, either way, and as the current tab changes, or how
  // many there are, so it shows whole; never past the first tab or the last. Where the
  // pointer was at a press is kept, for the tabs laid out after to find the one pressed,
  // as hit finds it.
  void scroll(VP::Cook &frame,
              const VP_VIEW::Rect &strip,
              std::int32_t reach,
              std::optional<std::size_t> current,
              std::int32_t across) {
    for (const VP::Event &event : frame.input().events()) {
      if (event.kind == VP::Event::Kind::pointer ||
          event.kind == VP::Event::Kind::wheel || event.kind == VP::Event::Kind::button)
        _moved_at = frame.index();
      if (event.kind == VP::Event::Kind::pointer)
        _pointer = event.at;
      else if (event.kind == VP::Event::Kind::wheel && VP_VIEW::contains(strip, _pointer))
        _pan -= (event.turn.x != 0.0f ? event.turn.x : event.turn.y) * wheel_cells *
                static_cast<float>(across);
      else if (event.kind == VP::Event::Kind::button && event.name == "left" &&
               event.down)
        _pressed = _pointer;
    }
    const auto room = static_cast<float>(strip.extent.x);
    if (current != _followed || _laid.size() != _followed_count) {
      _followed = current;
      _followed_count = _laid.size();
      if (current) {
        const VP_VIEW::Rect &tab = _laid[*current];
        _pan = std::min(_pan, static_cast<float>(tab.offset.x));
        _pan = std::max(_pan, static_cast<float>(right_of(tab)) - room);
      }
    }
    _pan = std::clamp(_pan, 0.0f, std::max(static_cast<float>(reach) - room, 0.0f));
  }

  // Nothing shown draws nothing, not even its ground, so a list with no room or no Items
  // costs no draw.
  void back(VP::Cook &frame, const VP_VIEW::Rect &place) {
    if (_flash && frame.index() - _flash->from >= flash_frames)
      _flash.reset();
    if (_shown->empty()) {
      frame.write(_rects, 0);
    } else if (_side_by_side) {
      const auto tabs = static_cast<std::uint32_t>(_shown->size());
      std::uint32_t edges = 0;
      for (std::size_t at = 0; at < _shown->size(); ++at)
        edges += edged(at) ? 1 : 0;
      const std::span<VP_VIEW::Rect> rects =
          frame.write(_rects, 1 + tabs + edges + (draws_tip() ? frame_and_fill : 0));
      rects[0] = grown(place, 0, VP_VIEW::role("panel"));
      std::ranges::copy(*_shown, rects.begin() + 1);
      if (_flash && _flash->tab < tabs) {
        VP_VIEW::Rect &flashed = rects[1 + _flash->tab];
        flashed.blend_role = VP_VIEW::role("error");
        flashed.blend = 1.0f - static_cast<float>(frame.index() - _flash->from) /
                                   static_cast<float>(flash_frames);
      }
      std::uint32_t next = 1 + tabs;
      for (std::size_t at = 0; at < _shown->size(); ++at)
        if (edged(at))
          rects[next++] = {.offset = (*_shown)[at].offset,
                           .extent = {(*_shown)[at].extent.x, edge_width},
                           .role = (*_items)[at].role.value_or(VP_VIEW::role("accent"))};
      if (draws_tip()) {
        rects[next] = grown(_tip_row, margin + frame_width, VP_VIEW::role("border"));
        rects[next + 1] = grown(_tip_row, margin, VP_VIEW::role("panel"));
      }
    } else {
      // An Item with no label is a rule across its row, as a menu's lines that join what
      // was pressed stand apart from those run once for each. A row within the current
      // one is lit under the pointer's, so the two add up.
      const bool marked = _current->extent.x != 0;
      const std::span<const VP_VIEW::Item> items =
          std::span(*_items).first(_shown->size());
      const auto rules = static_cast<std::uint32_t>(std::ranges::count_if(
          items, [](const VP_VIEW::Item &item) { return item.label.empty(); }));
      const auto within = static_cast<std::uint32_t>(std::ranges::count_if(
          items, [](const VP_VIEW::Item &item) { return lit_within(item); }));
      const std::optional<std::size_t> hovered = row_hovered(frame);
      const std::size_t ground = _framed ? frame_and_fill : 0;
      const std::span<VP_VIEW::Rect> rects = frame.write(
          _rects, ground + within + (hovered ? 1 : 0) + (marked ? 1 : 0) + rules);
      if (_framed) {
        rects[0] = grown(place, margin + frame_width, VP_VIEW::role("border"));
        rects[1] = grown(place, margin, VP_VIEW::role("panel"));
        // A column opened beside another lays its fill over their shared border, so the
        // two read as one.
        rects[1].extent.x += _joined != 0 ? frame_width : 0;
        rects[1].offset.x -= _joined > 0 ? frame_width : 0;
      }
      std::size_t next = ground;
      for (std::size_t at = 0; at < items.size(); ++at)
        if (lit_within(items[at]))
          rects[next++] = {.offset = (*_shown)[at].offset,
                           .extent = (*_shown)[at].extent,
                           .role = VP_VIEW::role("border"),
                           .clear = within_clear};
      if (hovered)
        rects[next++] = {.offset = (*_shown)[*hovered].offset,
                         .extent = (*_shown)[*hovered].extent,
                         .role = VP_VIEW::role("border"),
                         .clear = hover_clear};
      if (marked)
        rects[next++] = {.offset = _current->offset,
                         .extent = _current->extent,
                         .role = VP_VIEW::role("border")};
      for (std::size_t at = 0; at < _shown->size(); ++at)
        if (const VP_VIEW::Rect &row = (*_shown)[at]; (*_items)[at].label.empty())
          rects[next++] = {
              .offset = row.offset + glm::ivec2(0, row.extent.y / 2),
              .extent = {row.extent.x, static_cast<std::uint32_t>(frame_width)},
              .role = VP_VIEW::role("border")};
    }
  }

  // A row lit as within the current one; never a rule or the current row itself, so the
  // Rects a column writes stay within rect_room.
  static bool lit_within(const VP_VIEW::Item &item) {
    return item.within && !item.current && !item.label.empty();
  }

  // A strip's Item with an edge along its top, with edge=yes: current, shown, and not one
  // that toggles, whose fill shows it on.
  bool edged(std::size_t at) const {
    const VP_VIEW::Item &item = (*_items)[at];
    return _edge && item.current && !item.toggles && !item.label.empty() &&
           (*_shown)[at].extent.x != 0;
  }

  // With hover=yes, the row of a column the pointer is over, but a rule's; none for none.
  std::optional<std::size_t> row_hovered(VP::Cook &frame) {
    if (!_hover)
      return std::nullopt;
    for (const VP::Event &event : frame.input().events())
      if (event.kind == VP::Event::Kind::pointer)
        _pointer = event.at;
    for (std::size_t at = 0; at < _shown->size(); ++at)
      if (!(*_items)[at].label.empty() && VP_VIEW::contains((*_shown)[at], _pointer))
        return at;
    return std::nullopt;
  }

  // Each label in its Item's Rect: the row itself, or a tab's, and a tab's close mark in
  // its cell, muted, and the label of the tab the pointer is over whole below it. What
  // its room lacks is cut.
  void write_labels(VP::Cook &frame, glm::uvec2 cell) {
    Labels written{frame.write(_labels),
                   frame.write(_characters),
                   static_cast<float>(_font->font.cell.x)};
    for (std::uint32_t at = 0; at < _shown->size(); ++at) {
      if (!_side_by_side) {
        const VP_VIEW::Rect &row = (*_shown)[at];
        written.add(
            {.offset = row.offset,
             .extent = row.extent,
             .role = (*_items)[at].role.value_or(VP_VIEW::role("text"))},
            std::string_view((*_items)[at].label).substr(0, row.extent.x / cell.x));
        continue;
      }
      const std::int32_t middle =
          _laid[at].offset.y + static_cast<std::int32_t>(_laid[at].extent.y - cell.y) / 2;
      tab_label(written, at, middle, cell);
      if (const VP_VIEW::Rect &mark = (*_marks)[at]; mark.extent.x != 0)
        written.add({.offset = {mark.offset.x, middle},
                     .extent = {cell.x, cell.y},
                     .role = VP_VIEW::role("muted")},
                    mark_text);
    }
    if (draws_tip())
      written.add({.offset = _tip_row.offset,
                   .extent = _tip_row.extent,
                   .role = VP_VIEW::role("text")},
                  _tip_text);
    frame.write(_labels, written.label_count);
    frame.write(_characters, written.character_count); // the used length glyphs draws
  }

  // A tab's label a cell in from its left, cut at its start past tab_cells, and where the
  // strip cuts its tab, a character at a time; its lit end, as a conversation's * once
  // its turn is done, in its role while it is not current.
  void tab_label(Labels &written, std::size_t at, std::int32_t top, glm::uvec2 cell) {
    const VP_VIEW::Rect &shows = (*_shown)[at];
    if (shows.extent.x == 0)
      return;
    const VP_VIEW::Item &item = (*_items)[at];
    fit(_fitted, item.label, tab_cells);
    const auto wide = static_cast<std::int32_t>(cell.x);
    const std::int32_t start = _laid[at].offset.x + (joins(at) ? 0 : wide);
    const std::int32_t from = std::max(start, shows.offset.x);
    const std::int32_t to = std::min(
        {start + static_cast<std::int32_t>(std::min(_fitted.size(), tab_cells)) * wide,
         right_of(shows)});
    if (to <= from)
      return;
    const auto first = static_cast<std::size_t>((from - start) / wide);
    const auto last = std::min(_fitted.size(),
                               static_cast<std::size_t>((to - start + wide - 1) / wide));
    const std::size_t lit =
        item.current || !item.role
            ? last
            : std::max(first, _fitted.size() - std::min(item.lit, _fitted.size()));
    const auto add = [&](std::size_t begin, std::size_t end, std::uint32_t role) {
      if (end <= begin)
        return;
      const std::int32_t offset = start + static_cast<std::int32_t>(begin) * wide;
      const std::int32_t right =
          std::min(to, start + static_cast<std::int32_t>(end) * wide);
      written.add({.offset = {offset, top},
                   .extent = {static_cast<std::uint32_t>(right - offset), cell.y},
                   .role = role,
                   .cut = {static_cast<std::uint32_t>(std::max(from - offset, 0)), 0}},
                  std::string_view(_fitted).substr(begin, end - begin));
    };
    add(first, std::min(lit, last), text_of(item));
    if (lit < last)
      add(lit, last, *item.role);
  }

  // Where a column goes: in its place, or dropped below or right of it, as wide as its
  // labels.
  enum class Drop : std::uint8_t { no, below, right };
  // A stuck tab pressed, by its place among the Items, and the frame it was pressed in.
  struct Flash {
    std::size_t tab = 0;
    std::uint64_t from = 0;
  };
  bool _side_by_side = false;
  Drop _drop = Drop::no;
  Tip _tip_side = Tip::below;
  bool _hover = false; // whether a column's row under the pointer shows a faint fill
  bool _edge = false;  // whether a strip's current Items have an edge along their top
  bool _framed = true; // whether a column has its frame and fill, or only its rows show
  // The side a column dropped beside its place opened at, its fill joining there: 1
  // right, -1 left, 0 none.
  std::int32_t _joined = 0;
  const VP_VIEW::Items *_items = nullptr;
  const VP_VIEW::Rect *_place = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  VP::Upload<VP_VIEW::Rect> _rects;
  VP::Upload<VP_VIEW::Label> _labels;
  VP::Upload<VP_VIEW::Character> _characters;
  VP_VIEW::Rects *_shown = nullptr;  // a Rect each Item shown, in the order of the Items
  VP_VIEW::Rects *_marks = nullptr;  // and its close mark's, none for no mark
  VP_VIEW::Rect *_current = nullptr; // where the current Item shows; none for none
  VP_VIEW::Items *_tip_out = nullptr;  // a tip handed out, as one row
  VP_VIEW::Rect *_tip_place = nullptr; // and where it shows
  // Side by side: the cells a strip leaves free at its end, how far it is scrolled, in
  // pixels, the pointer as the events so far left it, as a column with hover=yes follows
  // it too, and the frame it last moved, pressed or turned the wheel in, none until it
  // first does, so a run that never points shows no tip, each tab whole before the strip
  // cuts it, the current tab it scrolled to last and how many there were then, and the
  // tab whose whole label, or line, shows as its tip, and where.
  std::uint32_t _end = 0;
  float _pan = 0.0f;
  glm::vec2 _pointer{};
  std::optional<std::uint64_t> _moved_at;
  std::vector<VP_VIEW::Rect> _laid;
  std::optional<std::size_t> _followed;
  std::size_t _followed_count = 0;
  std::optional<std::size_t> _tip;
  std::optional<std::size_t> _quiet; // the tab pressed, which shows no tip till left
  std::string_view _tip_text; // into its Item, which lasts the frame
  VP_VIEW::Rect _tip_row{};
  std::string _fitted; // a tab's label as it shows, kept so a frame allocates none
  // Where the pointer was at the frame's last press, until the tabs are laid out, and the
  // stuck tab pressed last, while it flashes.
  std::optional<glm::vec2> _pressed;
  std::optional<Flash> _flash;
};

} // namespace

VP_OPERATOR(List);
