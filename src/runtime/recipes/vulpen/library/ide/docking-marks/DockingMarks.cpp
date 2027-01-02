#include "contracts/Font.h"
#include "contracts/Label.h"
#include "contracts/Palette.h"
#include "contracts/Pointed.h"
#include "contracts/Rect.h"
#include "contracts/Seats.h"
#include "runtime/Operator.h"
#include "shared/Halves.h"
#include "shared/Labels.h"
#include "shared/Presented.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

// "From henceforth let no man trouble me: for I bear in my body the marks of the Lord
// Jesus." Galatians 6:17

constexpr std::string_view font_port = "font";
constexpr std::int32_t ring = 2; // how wide the frame where a drop puts a panel is
// How clear the accent filling that frame is: a fifth of it tints the panels under it,
// which show through, so the place reads at a glance and what it covers still reads.
constexpr float drop_clear = 0.8f;
constexpr std::uint32_t frame_rects = 4;
// The frame round each panel shown: two pixels wide, inside the panel, in the border's
// color, near the panel's own, so where each panel ends shows, but at a side a seam runs
// along, which ends the panel itself, all of its color a press takes. Over it, round the
// panel holding the node in focus, as wide a line in the text's color faded halfway
// toward the ground, a light grey, so it marks the panel without drawing the eye from
// what the panel shows, nor reading as a thing selected, which the accent marks. A side
// two panels share has one line, in the middle of the seam between them, so the focus
// going from one to the other lights the same pixels.
constexpr std::int32_t focus_ring = 2;
constexpr float focus_fade = 0.5f;
// A panel with no strip has no frame, as what it holds draws its own: the one holding the
// node in focus, while another shows, gets a line in the accent along its top instead, as
// of two desks beside each other the current one. It lies in the seam above the panel,
// the menubar's divider or another desk's, at the panel, as high as the line of a
// menubar's button, so it covers nothing the panel shows; or this many pixels inside the
// panel where no seam is.
constexpr std::uint32_t top_line = 2;
constexpr std::string_view close_text = "x";
constexpr std::string_view plus_text = "+";
constexpr std::uint32_t close_room = 32; // panels seated whose marks show, at most
constexpr std::uint32_t mark_room = 2 * close_room; // a close mark and a plus each
// A tip shows below its mark the line a press there sends, as a strip's tabs show
// theirs: in a frame and its fill, a margin round the line, which has room for a long
// panel's name.
constexpr std::uint32_t tip_rects = 2;
constexpr std::int32_t tip_margin = 3;
constexpr std::int32_t tip_frame = 1;
constexpr std::uint32_t tip_room = 256; // characters
// The sides of the docks' area a line's width is left free on, as bars past which that
// area comes leave it, which it draws in the border's role, as the seam above the area:
// joined by commas, as left,right,bottom, so the panels under a menubar are framed alike
// on each side; none while it names none.
constexpr std::string_view frame_param = "frame";
constexpr std::array<std::string_view, 4> frame_sides{"top", "bottom", "left", "right"};
// The seam above the area and the frame's sides, then a frame round each panel shown, as
// many as show marks, the line round the one in focus, or along its top where it has no
// strip, and the seam under the pointer, then a drop's, and its fill, then a tip's.
constexpr std::uint32_t rect_room = 1 + static_cast<std::uint32_t>(frame_sides.size()) +
                                    (close_room + 2) * frame_rects + 1 + 1 + tip_rects;

// What the line round the panel in focus goes round: the panel's area, but at a side a
// seam parts from another panel's, out to where the line lies in that seam's middle. A
// seam runs along the whole side of each panel it parts, as a dock's halves share it.
VP_VIEW::Rect focus_around(const VP_VIEW::Rect &area,
                           std::span<const VP_VIEW::Rect> seams) {
  const glm::ivec2 low = area.offset;
  const glm::ivec2 high = low + glm::ivec2(area.extent);
  glm::ivec2 from = low;
  glm::ivec2 to = high;
  for (const VP_VIEW::Rect &seam : seams)
    for (const glm::length_t along : {0, 1}) {
      const glm::length_t across = 1 - along;
      const glm::ivec2 start = seam.offset;
      const glm::ivec2 end = start + glm::ivec2(seam.extent);
      const std::int32_t spare = end[along] - start[along] - focus_ring;
      if (spare < 0 || start[across] >= high[across] || end[across] <= low[across])
        continue;
      if (start[along] == high[along])
        to[along] = start[along] + spare / 2 + focus_ring;
      else if (end[along] == low[along])
        from[along] = start[along] + spare / 2;
    }
  return {.offset = from, .extent = glm::uvec2(to - from)};
}

// Whether a seam runs along a side of a panel, the sides in the order a frame's edges are
// drawn: its top, its bottom, its left and its right.
bool runs_along(const VP_VIEW::Rect &seam, const VP_VIEW::Rect &area, std::size_t side) {
  const glm::length_t along = side < 2 ? 1 : 0;
  const glm::length_t across = 1 - along;
  const glm::ivec2 low = area.offset;
  const glm::ivec2 high = low + glm::ivec2(area.extent);
  const glm::ivec2 start = seam.offset;
  const glm::ivec2 end = start + glm::ivec2(seam.extent);
  return seam.extent.x != 0 && seam.extent.y != 0 && start[across] < high[across] &&
         end[across] > low[across] &&
         (side % 2 == 0 ? end[along] == low[along] : start[along] == high[along]);
}

// Where the line along a panel's top goes: at the foot of the seam that ends where the
// panel begins, as far as the panel is wide, or the panel's own first pixels where none
// does.
VP_VIEW::Rect line_over(const VP_VIEW::Rect &area,
                        const VP_VIEW::Rect &parting,
                        std::span<const VP_VIEW::Rect> seams) {
  const std::int32_t left = area.offset.x;
  const std::int32_t right = left + static_cast<std::int32_t>(area.extent.x);
  const auto above = [&](const VP_VIEW::Rect &seam) {
    return seam.extent.y != 0 &&
           seam.offset.y + static_cast<std::int32_t>(seam.extent.y) == area.offset.y &&
           seam.offset.x <= left &&
           seam.offset.x + static_cast<std::int32_t>(seam.extent.x) >= right;
  };
  const auto over = std::ranges::find_if(seams, above);
  const VP_VIEW::Rect *const seam = above(parting)        ? &parting
                                    : over != seams.end() ? &*over
                                                          : nullptr;
  const std::int32_t line =
      seam ? std::min(seam_line, static_cast<std::int32_t>(seam->extent.y)) : 0;
  return {.offset = {left, area.offset.y - line},
          .extent = {area.extent.x, seam ? static_cast<std::uint32_t>(line) : top_line},
          .role = VP_VIEW::role("accent")};
}

// Draws what a docking part marks its panels with, over them, from the seats that part
// hands it and what the pointer does there, reading no input and no view (RV11): a
// frame round each panel shown, and a line in the text's color round the one holding the
// node in focus, on the seams it shares;
// where a drop would put the panel dragged; an x at the end of each panel's tab strip
// and a plus before it; the line a press on one sends, below it, while the pointer rests
// there; the seam above the area, and the sides of its frame.
class DockingMarks final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _seats = &node.input<VP_VIEW::Seats>("seats");
    _pointed = &node.input<VP_VIEW::Pointed>("pointed");
    _font = &node.input<VP_VIEW::Metrics>(font_port);
    _frame = split_names(node.param<std::string>(frame_param, ""));
    for (const std::string &side : _frame)
      if (std::ranges::find(frame_sides, side) == frame_sides.end())
        throw std::runtime_error(
            std::format("frame side {} is none of top, bottom, left or right", side));
    _rects = node.upload<VP_VIEW::Rect>("rects", rect_room);
    _labels = node.upload<VP_VIEW::Label>("labels", mark_room + 1);
    _characters = node.upload<VP_VIEW::Character>("characters", mark_room + tip_room);
  }

  void cook(VP::Cook &frame) override {
    const std::vector<VP_VIEW::Seated> &seated = _seats->seated;
    const glm::uvec2 cell = _font->font.cell;
    const std::span<VP_VIEW::Rect> rects = frame.write(_rects);
    std::uint32_t written = 0;
    if (_seats->parting.seam.extent.x != 0)
      rects[written++] = parting_at();
    for (const std::string &side : _frame)
      rects[written++] = frame_side(side);
    const std::optional<std::size_t> framed = _seats->framed;
    std::uint32_t ringed = 0;
    for (std::size_t at = 0; at < seated.size() && ringed + 1 < close_room; ++at) {
      const VP_VIEW::Rect &area = seated[at].area;
      if (area.extent.x == 0 || area.extent.y == 0 || seated[at].strip.extent.y == 0)
        continue;
      ++ringed;
      const std::span<VP_VIEW::Rect> edges = rects.subspan(written, frame_rects);
      written += ring_round(edges, area, focus_ring, {.role = VP_VIEW::role("border")});
      for (std::size_t side = 0; side < edges.size(); ++side)
        if (const auto ends =
                [&](const VP_VIEW::Rect &seam) { return runs_along(seam, area, side); };
            ends(_seats->parting.seam) || std::ranges::any_of(_seats->seams, ends))
          edges[side].extent = {}; // the seam ends the panel there
    }
    if (framed && seated[*framed].strip.extent.y != 0) {
      written += ring_round(rects.subspan(written),
                            focus_around(seated[*framed].area, _seats->seams),
                            focus_ring,
                            {.role = VP_VIEW::role("text"),
                             .blend_role = VP_VIEW::role("background"),
                             .blend = focus_fade});
      // The seam the pointer is on stays lit whole, as its split lights it.
      const auto lit =
          std::ranges::find_if(_seats->seams, [&](const VP_VIEW::Rect &seam) {
            return VP_VIEW::contains(seam, _pointed->at);
          });
      if (lit != _seats->seams.end())
        rects[written++] = {.offset = lit->offset,
                            .extent = lit->extent,
                            .role = VP_VIEW::role("accent")};
    } else if (framed && std::ranges::count_if(seated, [](const VP_VIEW::Seated &each) {
                           return each.area.extent.x != 0 && each.area.extent.y != 0;
                         }) > 1)
      rects[written++] =
          line_over(seated[*framed].area, _seats->parting.seam, _seats->seams);
    if (_pointed->drop)
      written += drop_at(rects.subspan(written), *_pointed->drop);
    const bool tipped = !_pointed->tip.empty();
    const VP_VIEW::Rect row = tipped ? tip_row(cell) : VP_VIEW::Rect{};
    if (tipped) {
      rects[written++] = grown(row, tip_margin + tip_frame, VP_VIEW::role("border"));
      rects[written++] = grown(row, tip_margin, VP_VIEW::role("panel"));
    }
    frame.write(_rects, written);
    write_marks(frame, cell, tipped, row);
  }

  // The seam above the area, in the border's role, or the accent's under the pointer and
  // while it is held, when it follows the pointer between the bar's top and where the
  // strip ends shown.
  VP_VIEW::Rect parting_at() const {
    const VP_VIEW::Parting &parting = _seats->parting;
    VP_VIEW::Rect seam = parting.seam;
    if (_pointed->parting) {
      const std::int32_t top = seam.offset.y - parting.strip;
      seam.offset.y =
          std::clamp(static_cast<std::int32_t>(_pointed->at.y) - seam_width / 2,
                     top,
                     top + parting.shown);
    }
    seam.role = _pointed->parting || VP_VIEW::contains(seam, _pointed->at)
                    ? VP_VIEW::role("accent")
                    : VP_VIEW::role("border");
    return seam;
  }

  // A side of the frame, a line's width along that edge of the area, in the border's
  // role, as the seam above the area at rest.
  VP_VIEW::Rect frame_side(std::string_view side) const {
    const VP_VIEW::Rect &area = _seats->area;
    const glm::ivec2 size(area.extent);
    const std::int32_t width = std::min({seam_line, size.x, size.y});
    VP_VIEW::Rect edge{
        .offset = area.offset, .extent = area.extent, .role = VP_VIEW::role("border")};
    if (side == "top" || side == "bottom")
      edge.extent.y = static_cast<std::uint32_t>(width);
    else
      edge.extent.x = static_cast<std::uint32_t>(width);
    if (side == "bottom")
      edge.offset.y += size.y - width;
    else if (side == "right")
      edge.offset.x += size.x - width;
    return edge;
  }

  // A frame round a Rect, width pixels wide, inside it, in the colors given. Returns how
  // many Rects it took.
  static std::uint32_t ring_round(std::span<VP_VIEW::Rect> rects,
                                  const VP_VIEW::Rect &at,
                                  std::int32_t width,
                                  const VP_VIEW::Rect &colors) {
    const glm::ivec2 low = at.offset;
    const glm::uvec2 size = at.extent;
    const auto wide = static_cast<std::uint32_t>(width);
    rects[0] = {.offset = low, .extent = {size.x, wide}};
    rects[1] = {.offset = low + glm::ivec2(0, static_cast<std::int32_t>(size.y) - width),
                .extent = {size.x, wide}};
    rects[2] = {.offset = low, .extent = {wide, size.y}};
    rects[3] = {.offset = low + glm::ivec2(static_cast<std::int32_t>(size.x) - width, 0),
                .extent = {wide, size.y}};
    for (VP_VIEW::Rect &edge : rects.first(frame_rects)) {
      edge.role = colors.role;
      edge.blend_role = colors.blend_role;
      edge.blend = colors.blend;
    }
    return frame_rects;
  }

  // Where a drop would put the panel dragged: filled faintly in the accent, and framed in
  // it. Returns how many Rects it took.
  static std::uint32_t drop_at(std::span<VP_VIEW::Rect> rects,
                               const VP_VIEW::Rect &place) {
    rects[0] = {.offset = place.offset,
                .extent = place.extent,
                .role = VP_VIEW::role("accent"),
                .clear = drop_clear};
    return 1 +
           ring_round(rects.subspan(1), place, ring, {.role = VP_VIEW::role("accent")});
  }

  // Where a tip's line shows: below its mark, its end under the mark's, moved in to keep
  // its frame inside the window.
  VP_VIEW::Rect tip_row(glm::uvec2 cell) const {
    const VP_VIEW::Rect &mark = _pointed->tipped;
    constexpr std::int32_t edge = tip_margin + tip_frame;
    const auto wide = static_cast<std::int32_t>(_pointed->tip.size() * cell.x);
    const std::int32_t right = mark.offset.x + static_cast<std::int32_t>(mark.extent.x);
    return {.offset = {std::max(right - edge - wide, edge),
                       mark.offset.y + static_cast<std::int32_t>(mark.extent.y) + edge},
            .extent = {static_cast<std::uint32_t>(wide), cell.y}};
  }

  // An x a panel shown, in the middle of its close mark's cells, and a plus before it,
  // muted, or in the text's color under the pointer; and a tip's line in its row.
  void
  write_marks(VP::Cook &frame, glm::uvec2 cell, bool tipped, const VP_VIEW::Rect &row) {
    Labels written{frame.write(_labels),
                   frame.write(_characters),
                   static_cast<float>(_font->font.cell.x)};
    // In whole numbers with a sign: the strip of a panel lower than a row of text, as a
    // zoom in leaves a low one, is lower than the cell, and its mark's middle still is
    // the strip's.
    const auto mark = [&](const VP_VIEW::Rect &at, std::string_view text) {
      if (at.extent.x > 0)
        written.add({.offset = at.offset + (glm::ivec2(at.extent) - glm::ivec2(cell)) / 2,
                     .extent = cell,
                     .role = VP_VIEW::contains(at, _pointed->at)
                                 ? VP_VIEW::role("text")
                                 : VP_VIEW::role("muted")},
                    text);
    };
    for (const VP_VIEW::Seated &seated : _seats->seated) {
      mark(seated.close, close_text);
      mark(seated.plus, plus_text);
    }
    if (tipped)
      written.add(
          {.offset = row.offset, .extent = row.extent, .role = VP_VIEW::role("text")},
          _pointed->tip);
    frame.write(_labels, written.label_count);
    frame.write(_characters, written.character_count); // the used length glyphs draws
  }

  const VP_VIEW::Seats *_seats = nullptr;
  const VP_VIEW::Pointed *_pointed = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  std::vector<std::string> _frame; // the sides its frame param names
  VP::Upload<VP_VIEW::Rect> _rects;
  VP::Upload<VP_VIEW::Label> _labels; // the marks', and a tip's
  VP::Upload<VP_VIEW::Character> _characters;
};

} // namespace

VP_OPERATOR(DockingMarks);
