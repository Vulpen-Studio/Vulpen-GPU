#pragma once

#include "Arranged.h"
#include "Boxes.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: where each box shows, which the
// graph alone works out, but for the boxes a person placed, and the way each curve runs.
// Both are worked out together, as the lanes widen the gaps between the boxes and the
// tracks push the boxes down.
namespace {

// "And hath put all things under his feet, and gave him to be the head over all things to
// the church," Ephesians 1:22

constexpr std::int32_t pad = 4;         // in pixels, above and below a box's rows
constexpr std::int32_t column_gap = 4;  // in cells, between columns besides their lanes
constexpr std::int32_t name_margin = 1; // in cells, either side of a row in its box
// How small a person may make any box, in cells of its rows: a few characters of its
// name's row, its rows cut where it ends.
constexpr glm::uvec2 least_cells{4, 1};
// What the row standing for the rows a box lists past those it shows reads.
constexpr std::string_view more_text = "... {} more";
// The same of a file's lines, and of those scrolled past, above the ones that show.
constexpr std::string_view more_lines_text = "... {} more line{}";
constexpr std::string_view past_lines_text = "... {} line{} above";
constexpr std::string_view both_lines_text = "... {} above, {} more line{}";
// As wide as a box starts for the lines of a file, in columns: most of them show whole,
// and a longer one shows the rest as the box is scrolled across or made wider.
constexpr std::size_t line_columns = 56;
// A preview under a box's rows: as tall, as it first shows an image, as this share of the
// box's width, or as many rows as it first shows of a file; and never less than
// preview_least rows. Its divider is a pixel tall at the top of it.
constexpr float preview_aspect = 9.0f / 16.0f;
constexpr std::size_t preview_rows = 8;
constexpr std::size_t preview_least = 2;
// The mark at the name of what a box's preview shows: its two characters, a blank and
// the arrow, after a row on its left or before one on its right.
constexpr std::size_t shown_mark = 2;
constexpr std::size_t no_gap = static_cast<std::size_t>(-1); // a track's, in a channel
// How much wider than tall a graph whose columns wrap aims to be, as a window is.
constexpr float wrap_aspect = 1.6f;
// A line of the ground every so many pixels of the graph at zoom 1, which its shaders
// draw as its C++ hands them this, which the graph lays its boxes out on, and which a box
// moved and a corner pulled snap to.
constexpr std::int32_t line_spacing = 24;

// A length from a line to the line at its end or past it, so what the graph alone lays
// out starts and ends on the ground's lines, holding what it must.
constexpr std::int32_t on_lines(std::int32_t length) {
  return (length + line_spacing - 1) / line_spacing * line_spacing;
}

// Where the graph alone puts its first box: a line in from the left and a line down, so
// a home that fits shows the boxes as far in.
glm::ivec2 margin_of() {
  return glm::ivec2(line_spacing);
}

// The least any box may be, at zoom 1: least_cells of its rows, a cell either side and a
// pad above and below them.
glm::ivec2 least_of(glm::uvec2 cell) {
  return glm::ivec2(least_cells * cell) +
         glm::ivec2(2 * name_margin * static_cast<std::int32_t>(cell.x), 2 * pad);
}

// The middle of a box's row from its top, its name's row before the first, where a
// relation ends.
float row_y(std::size_t row, glm::uvec2 cell) {
  const float rows = row == title_row ? -1.0f : static_cast<float>(row);
  return static_cast<float>(pad) + (rows + 1.5f) * static_cast<float>(cell.y);
}

// Where a box shows at zoom 1, from the graph's top left, and how large it is.
struct Placed {
  glm::ivec2 at{};
  glm::uvec2 extent{};
  glm::uvec2 natural{}; // as large as its rows
  glm::uvec2 least{};   // as small as a person may make it: least_cells
  // Of the rows its box lists, from which they start, how many show, and how many the row
  // standing for the rest counts; and how many rows come after them.
  std::size_t list_from = 0;
  std::size_t listed = 0;
  std::size_t more = 0;
  std::size_t after = 0;
  // Of a file's lines, how many of those it lists are scrolled past, above the ones that
  // show, and how many columns of each, left of them; and how many columns may be.
  std::size_t past = 0;
  std::size_t across = 0;
  std::size_t across_most = 0;
  std::size_t column = 0;
  // Where its rows end, from its top, and the preview under them starts: as tall as it
  // is, for a box showing none. Its rows' part as it is without a preview, which its
  // preview starts under, as tall as every row needs, and the preview as tall as it
  // starts, before a person makes the rows or the preview taller or shorter.
  std::int32_t split = 0;
  std::int32_t split_natural = 0;
  std::int32_t rows_natural = 0;
  std::int32_t preview_natural = 0;
  // Whether a divider parts its rows from the preview under them; not of a box with no
  // rows, whose preview starts right under its name.
  bool divided = false;
};

// What a box shows under its rows, as the graph's previews param asks: an image, or so
// many rows of a file; neither for none. A file's own box, which lists no row to be as
// wide as, starts as wide as the longest of them, up to line_columns.
struct Shows {
  bool image = false;
  std::size_t code = 0;
  std::size_t columns = 0;
  bool any() const {
    return image || code != 0;
  }
};

// A curve's run between two boxes, from the one holding its writer to the one holding its
// reader, back when it runs against the columns, as one closing a cycle does.
struct Leg {
  std::size_t writer = 0;
  std::size_t reader = 0;
  bool back = false;
  // The gap it turns in after its writer, a gap before each column and one after the
  // last, and the one before its reader, the same where it turns once.
  std::size_t out = 0;
  std::size_t in = 0;
};

// A connection's lane in a gap, how far across from the graph's left; or its track in the
// channel above the columns or below them, how far down from its top. Its curves share
// it.
struct Lane {
  std::size_t wire = 0;
  std::size_t gap = no_gap;
  float at = 0.0f;
};

// An end's waypoints, the places its curve passes from the graph's top left at zoom 1,
// straight from each to the next, among all of them.
struct Route {
  std::size_t first = 0;
  std::size_t count = 0;
};

// A connection as it is laid out: the height it leaves at, which picks the channel nearer
// it; and, if a leg of it turns in two gaps, its track, the gaps the track spans, its
// channel and its number.
struct Wire {
  std::size_t wire = 0;
  float from = 0.0f;
  bool tracked = false;
  std::size_t first = 0;
  std::size_t last = 0;
  bool above = false;
  std::size_t track = 0;
};

// A connection's turn in a gap, as the lanes there are ordered: the heights it comes to
// the lane from at the lane's left and goes on to at its right, summed, then their
// means, and how far it spans.
struct Turn {
  std::size_t wire = 0;
  std::size_t gap = 0;
  float left = 0.0f;
  std::uint32_t lefts = 0;
  float right = 0.0f;
  std::uint32_t rights = 0;
  float low = 0.0f;
  float high = 0.0f;
};

// The graph's layout: each box as large as its rows, and all of them in columns, a box a
// column past every box it reads from, down each column in the manifest's order; a box a
// person placed where they put it. And each curve's way: it turns only in the lanes of
// the gaps between columns and runs past a column only along a track of the channel above
// the columns or below them, the gaps and the channels as wide as what they hold; so it
// runs over no box and no other's lane.
class Layout {
public:
  void lay_out(const Boxes &boxes,
               const Arranged &arranged,
               std::span<const Shows> shows,
               glm::uvec2 scrolled,
               glm::uvec2 cell) {
    const std::size_t count = boxes.boxes.size();
    _placed.assign(count, {});
    _shows = shows;
    _scrolled = scrolled;
    // Cleared, not made anew, so a layout allocates nothing once they grew (CPP10).
    _lanes.clear();
    legs(boxes);
    for (std::size_t box = 0; box < count; ++box)
      size(boxes, box, arranged, cell);
    if (count != 0)
      columns(boxes, arranged, cell);
    route(boxes, cell);
  }

  std::span<const Placed> placed() const {
    return _placed;
  }
  // A curve's way, by its end, through the waypoints.
  std::span<const Route> routes() const {
    return _routes;
  }
  std::span<const glm::vec2> waypoints() const {
    return _waypoints;
  }
  // The middle of a box's row from its top, the row standing for the rest for one it
  // lists past those it shows, or of its last row shown where it is made smaller than
  // its rows, above its preview, so a curve to a row cut off lands on the box; never
  // above its name's.
  float row_in(std::size_t box, std::size_t row, glm::uvec2 cell) const {
    const float last = static_cast<float>(_placed[box].split) - static_cast<float>(pad) -
                       static_cast<float>(cell.y) / 2.0f;
    return std::min(row_y(slot_of(_placed[box], row), cell),
                    std::max(row_y(title_row, cell), last));
  }

  // How tall the rows' part of a box as tall as total may be with a preview under it, as
  // its divider snaps: its name and at least one row, at most as tall as every row needs,
  // whole rows each, and a preview of preview_least rows left under them. The nearest of
  // those to a height.
  static std::int32_t
  split_near(std::int32_t natural, std::int32_t total, float height, glm::uvec2 cell) {
    const auto row = static_cast<float>(cell.y);
    const auto fewest = static_cast<std::int32_t>(2 * cell.y) + 2 * pad;
    const auto most = std::max(
        fewest,
        std::min(natural, total - static_cast<std::int32_t>(preview_least * cell.y)));
    const float rows = std::round((height - 2.0f * static_cast<float>(pad)) / row);
    return std::clamp(static_cast<std::int32_t>(rows * row) + 2 * pad, fewest, most);
  }

  // How many rows a box shows below its name: its own, those it lists that show, one for
  // the rest, and those after them.
  static std::size_t shown_rows(const Placed &placed) {
    return placed.list_from + placed.listed + (cuts(placed) ? 1 : 0) + placed.after;
  }

  // Whether it lists rows that do not show, which one row then stands for.
  static bool cuts(const Placed &placed) {
    return placed.past + placed.more != 0;
  }

  // The row a box shows at a place below its name; more_row for the row standing for the
  // rest.
  static std::size_t row_at(const Placed &placed, std::size_t slot) {
    const std::size_t listed_end = placed.list_from + placed.listed;
    if (slot < placed.list_from)
      return slot;
    if (slot < listed_end)
      return slot + placed.past;
    if (cuts(placed) && slot == listed_end)
      return more_row;
    return slot + placed.past + placed.more - (cuts(placed) ? 1 : 0);
  }

  // Where a box shows a row below its name: one it lists past those it shows, at the row
  // standing for the rest; one scrolled past, at its name.
  static std::size_t slot_of(const Placed &placed, std::size_t row) {
    const std::size_t listed_end = placed.list_from + placed.listed;
    if (row == title_row || row < placed.list_from)
      return row;
    if (row < placed.list_from + placed.past)
      return title_row;
    if (row < listed_end + placed.past)
      return row - placed.past;
    if (row < listed_end + placed.past + placed.more)
      return listed_end;
    return row - placed.past - placed.more + (cuts(placed) ? 1 : 0);
  }

  // Where a box's rows end, from its top: its name and the rows it shows, a pad above and
  // below them.
  std::int32_t rows_end(std::size_t box, glm::uvec2 cell) const {
    return static_cast<std::int32_t>((1 + shown_rows(_placed[box])) * cell.y) + 2 * pad;
  }

private:
  // Each end's leg, by the end. Then which run against the columns: a depth-first walk
  // from each box in turn finds those leading back to a box it is still walking from.
  void legs(const Boxes &boxes) {
    _legs.clear();
    for (const End &end : boxes.ends)
      _legs.push_back({.writer = end.from, .reader = end.to});
    _walked.assign(boxes.boxes.size(), Walk::not_yet);
    for (std::size_t box = 0; box < boxes.boxes.size(); ++box)
      if (_walked[box] == Walk::not_yet)
        walk(box);
  }

  enum class Walk : std::uint8_t { not_yet, walking, walked };

  void walk(std::size_t box) {
    _walked[box] = Walk::walking;
    for (Leg &leg : _legs)
      if (leg.writer == box) {
        if (_walked[leg.reader] == Walk::walking)
          leg.back = true;
        else if (_walked[leg.reader] == Walk::not_yet)
          walk(leg.reader);
      }
    _walked[box] = Walk::walked;
  }

  // A box's own size: as wide as its widest row with a cell either side, and as tall as
  // its rows with pad above and below them, each to the ground's next line, so the box
  // fits its content and the lines; or as a person made it, larger or smaller, down to
  // least_cells, what its rows lack cut where it ends.
  void
  size(const Boxes &boxes, std::size_t box, const Arranged &arranged, glm::uvec2 cell) {
    const auto margin = static_cast<std::int32_t>(name_margin * cell.x);
    const Box &shown = boxes.boxes[box];
    const std::span<const BoxRow> rows = rows_in(boxes, box);
    const Shows wants = box < _shows.size() ? _shows[box] : Shows{};
    Placed &placed = _placed[box];
    placed.list_from = shown.list_from;
    placed.listed = std::min(shown.listed, shown.lines ? line_room : listed_room);
    placed.more = shown.listed - placed.listed;
    placed.after = shown.rows - shown.list_from - shown.listed;
    // Each row as wide as the mark at what a preview shows, which may be any of them.
    const std::size_t marked = wants.any() ? shown_mark : 0;
    std::size_t widest =
        std::max(shown.title.size() + marked, std::min(wants.columns, line_columns));
    for (std::size_t slot = 0; slot < shown_rows(placed); ++slot) {
      const std::size_t row = row_at(placed, slot);
      widest = std::max(
          widest,
          row == more_row
              ? (shown.lines ? std::formatted_size(more_lines_text, placed.more, 's')
                             : std::formatted_size(more_text, placed.more))
              : rows[row].text.size() + rows[row].written.size() + marked +
                    (rows[row].text.empty() || rows[row].written.empty() ? 0 : 1));
    }
    if (shown.lines)
      widest = std::min(widest, line_columns);
    const std::int32_t text = static_cast<std::int32_t>(widest * cell.x) + 2 * margin;
    placed.natural = glm::uvec2(on_lines(text), on_lines(rows_end(box, cell)));
    placed.least = glm::uvec2(least_of(cell));
    placed.extent = placed.natural;
    const auto sized = arranged.sizes.find(shown.name);
    if (sized != arranged.sizes.end())
      placed.extent = glm::max(placed.least, glm::uvec2(glm::max(sized->second, 0)));
    placed.split_natural = static_cast<std::int32_t>(placed.extent.y);
    placed.rows_natural = static_cast<std::int32_t>(placed.natural.y);
    // While it shows a preview, its rows as tall as a drag on its divider or a corner
    // left them; its size is its own without one. With no rows, only its name's band
    // stays above the preview.
    const auto kept =
        wants.any() ? arranged.previews.find(shown.name) : arranged.previews.end();
    placed.divided = wants.any() && shown.rows != 0;
    if (wants.any() && !placed.divided) {
      placed.split_natural = pad + static_cast<std::int32_t>(cell.y);
      placed.extent.y = static_cast<std::uint32_t>(placed.split_natural);
      placed.least.y = placed.extent.y;
    } else if (kept != arranged.previews.end())
      placed.extent.y = static_cast<std::uint32_t>(
          std::max(kept->second.x, static_cast<std::int32_t>(placed.least.y)));
    if (sized != arranged.sizes.end() || kept != arranged.previews.end())
      list_in(placed, shown.listed, cell);
    if (shown.lines)
      scroll(placed, rows, cell);
    placed.split = static_cast<std::int32_t>(placed.extent.y);
    if (wants.any())
      under_rows(placed,
                 wants,
                 kept == arranged.previews.end() ? std::nullopt
                                                 : std::optional(kept->second.y),
                 cell);
  }

  // The lines a file's box lists, as far down and across as they are scrolled, no farther
  // than its last line and the end of its longest; how wide it starts is as unscrolled,
  // so it keeps its size as they scroll.
  void scroll(Placed &placed, std::span<const BoxRow> rows, glm::uvec2 cell) const {
    std::size_t longest = 0;
    for (const BoxRow &row : rows)
      longest = std::max(longest, row.text.size());
    const std::size_t room =
        placed.extent.x / cell.x - std::min(placed.extent.x / cell.x, 2u * name_margin);
    placed.across_most = longest - std::min(longest, room);
    placed.across = std::min<std::size_t>(_scrolled.x, placed.across_most);
    if (placed.listed != 0)
      placed.past = std::min<std::size_t>(_scrolled.y, placed.more);
    placed.more -= placed.past;
  }

  // A preview under a box's rows: as tall as a person made it, or as it starts, an
  // image's as preview_aspect of the box's width, a file's as the rows it shows; the box
  // grows by it, so its rows keep their room.
  static void under_rows(Placed &placed,
                         const Shows &wants,
                         std::optional<std::int32_t> kept,
                         glm::uvec2 cell) {
    const auto least = static_cast<std::int32_t>(preview_least * cell.y);
    const std::int32_t starts =
        wants.image ? on_lines(static_cast<std::int32_t>(std::round(
                          static_cast<float>(placed.extent.x) * preview_aspect)))
                    : static_cast<std::int32_t>(wants.code * cell.y) + 2 * pad;
    placed.preview_natural = std::max(least, starts);
    const std::int32_t preview = std::max(least, kept.value_or(placed.preview_natural));
    placed.extent.y = static_cast<std::uint32_t>(placed.split + preview);
    placed.natural.y = static_cast<std::uint32_t>(
        (placed.divided ? placed.rows_natural : placed.split) + placed.preview_natural);
    placed.least.y += static_cast<std::uint32_t>(least);
  }

  // As many of the rows a box lists as its height holds below its name and its own rows,
  // the row standing for the rest taking one; every one where all of them fit, so a box
  // made larger lists more than listed_room. Where its own rows and that row do not fit
  // either, the rows from its top that do, and the row standing for every row after
  // them, so a box made small never cuts a row off unmarked.
  static void list_in(Placed &placed, std::size_t listed, glm::uvec2 cell) {
    const std::int32_t room = static_cast<std::int32_t>(placed.extent.y) - 2 * pad;
    const std::size_t rows = room > 0 ? static_cast<std::size_t>(room) / cell.y : 0;
    const std::size_t own = 1 + placed.list_from + placed.after;
    if (rows >= own + listed) {
      placed.listed = listed;
      placed.more = 0;
    } else if (rows > own) {
      placed.listed = rows - own - 1;
      placed.more = listed - placed.listed;
    } else {
      const std::size_t total = placed.list_from + listed + placed.after;
      placed.list_from = rows > 2 ? rows - 2 : 0; // below the name, above the rest's row
      placed.listed = 0;
      placed.more = total - placed.list_from;
      placed.after = 0;
    }
  }

  // A box a column past every box that it reads from, each column as wide as its widest
  // box, its boxes one under the other, a row of text apart, below the channel above
  // them, and each gap as wide as its lanes and a column's gap. Where a person placed a
  // box, each shows where it was placed or the graph alone put it, and the columns the
  // curves keep to are the runs of boxes whose widths meet, left to right.
  void columns(const Boxes &boxes, const Arranged &arranged, glm::uvec2 cell) {
    const std::size_t count = wrap(boxes, order(), cell);
    const glm::ivec2 start = margin_of();
    stack(count, start);
    const bool moved = std::ranges::any_of(
        boxes.boxes, [&](const Box &box) { return arranged.places.contains(box.name); });
    if (!moved)
      channels(boxes, cell, start, false);
    widen(count, cell, start);
    place(boxes, arranged);
    if (moved) {
      const std::size_t met = runs();
      channels(boxes, cell, start, true);
      spread(met, cell);
    }
  }

  // Each box at its column's left, or where a person placed it. Beside boxes placed,
  // those the graph alone puts, as a view loaded or a node added since, keep their
  // columns but start a line under the boxes placed, at their left, not where the graph
  // starts with none placed, which the boxes placed may lie far from; what lies outside
  // keeps its side.
  void place(const Boxes &boxes, const Arranged &arranged) {
    constexpr std::int32_t far = std::numeric_limits<std::int32_t>::max();
    glm::ivec2 placed_from(far, -far); // the boxes placed: their left, and their bottom
    glm::ivec2 alone_from(far);        // the boxes the graph alone puts: their top left
    for (std::size_t box = 0; box < _placed.size(); ++box) {
      Placed &placed = _placed[box];
      placed.at.x = _lefts[placed.column];
      const auto found = arranged.places.find(boxes.boxes[box].name);
      if (found != arranged.places.end())
        placed.at = found->second;
      if (!boxes.boxes[box].role)
        continue;
      const glm::ivec2 end = placed.at + glm::ivec2(placed.extent);
      if (found == arranged.places.end())
        alone_from = glm::min(alone_from, placed.at);
      else
        placed_from = {std::min(placed_from.x, placed.at.x),
                       std::max(placed_from.y, end.y)};
    }
    if (placed_from.x == far || alone_from.x == far)
      return;
    const glm::ivec2 by = placed_from + glm::ivec2(0, line_spacing) - alone_from;
    for (std::size_t box = 0; box < _placed.size(); ++box)
      if (boxes.boxes[box].role && !arranged.places.contains(boxes.boxes[box].name))
        _placed[box].at += by;
  }

  // Each column as wide as its widest box, and its boxes one under the other, a line of
  // the ground apart, so each starts on one.
  void stack(std::size_t count, glm::ivec2 start) {
    _widths.assign(count, 0);
    _downs.assign(count, start.y);
    for (Placed &placed : _placed) {
      _widths[placed.column] =
          std::max(_widths[placed.column], static_cast<std::int32_t>(placed.extent.x));
      placed.at.y = _downs[placed.column];
      _downs[placed.column] += static_cast<std::int32_t>(placed.extent.y) + line_spacing;
    }
  }

  // Where a person placed boxes, each box's column the run of boxes, left to right, whose
  // widths meet, so the gaps between the runs are free; each run's left and width.
  // Returns how many runs there are.
  std::size_t runs() {
    _sorted.resize(_placed.size());
    std::ranges::generate(_sorted, [at = std::size_t{0}]() mutable { return at++; });
    std::ranges::sort(_sorted, {}, [&](std::size_t box) { return _placed[box].at.x; });
    _lefts.clear();
    _widths.clear();
    std::int32_t right = 0;
    for (const std::size_t box : _sorted) {
      Placed &placed = _placed[box];
      if (_lefts.empty() || placed.at.x >= right) {
        _lefts.push_back(placed.at.x);
        _widths.push_back(0);
      }
      right = std::max(_lefts.back() + _widths.back(),
                       placed.at.x + static_cast<std::int32_t>(placed.extent.x));
      _widths.back() = right - _lefts.back();
      placed.column = _lefts.size() - 1;
    }
    return _lefts.size();
  }

  // Where a person placed boxes, each gap's lanes a lane apart in its middle, or spread
  // across it where it is narrower; before the first run and after the last, a lane
  // apart from it.
  void spread(std::size_t count, glm::uvec2 cell) {
    const auto lane = static_cast<float>(cell.x);
    _gaps.assign(count + 1, 0); // its lanes, for now
    for (const Lane &placed : _lanes)
      if (placed.gap != no_gap)
        ++_gaps[placed.gap];
    _ins.assign(count + 1, 0);
    for (Lane &placed : _lanes) {
      if (placed.gap == no_gap)
        continue;
      const std::size_t gap = placed.gap;
      const auto lanes = static_cast<float>(_gaps[gap]);
      const auto nth = static_cast<float>(_ins[gap]++);
      if (gap == 0) {
        placed.at = static_cast<float>(_lefts.front()) - (lanes - nth) * lane;
        continue;
      }
      const auto left = static_cast<float>(_lefts[gap - 1] + _widths[gap - 1]);
      const float room =
          gap == count ? (lanes + 1.0f) * lane : static_cast<float>(_lefts[gap]) - left;
      const float step = std::min(lane, room / (lanes + 1.0f));
      placed.at = left + (room - (lanes - 1.0f) * step) / 2.0f + nth * step;
    }
  }

  // Each box a column past every box that it reads from, a leg closing a cycle ordering
  // none. Returns how many columns there are.
  std::size_t order() {
    for (std::size_t round = 0; round < _placed.size(); ++round) {
      bool moved = false;
      for (const Leg &leg : _legs)
        if (!leg.back && _placed[leg.reader].column < _placed[leg.writer].column + 1) {
          _placed[leg.reader].column = _placed[leg.writer].column + 1;
          moved = true;
        }
      if (!moved)
        break;
    }
    std::size_t count = 0;
    for (const Placed &placed : _placed)
      count = std::max(count, placed.column + 1);
    return count;
  }

  // A column taller than the graph should be goes on beside itself, a box at a time, as
  // the boxes no relation orders stack in the first, so a folder of many files reads as a
  // block rather than a tower; the columns after it move right, so every connection and
  // relation still runs left to right. A column may reach as tall as a graph as large as
  // its boxes and the room between them would be at wrap_aspect, or its tallest box. A
  // file nothing orders, as the manifest, stays under the first column, off the row of
  // nodes, where wrapping it would put it between a writer and its reader. Returns how
  // many columns there are.
  std::size_t wrap(const Boxes &boxes, std::size_t count, glm::uvec2 cell) {
    const auto kept_under = [&](std::size_t box) {
      return _placed[box].column == 0 && !boxes.boxes[box].opens.empty();
    };
    const auto across = static_cast<float>(column_gap * cell.x);
    float room = 0.0f;
    std::int32_t tallest = 0;
    for (std::size_t box = 0; box < _placed.size(); ++box) {
      if (kept_under(box))
        continue;
      const Placed &placed = _placed[box];
      const auto tall = static_cast<std::int32_t>(placed.extent.y) + line_spacing;
      room += (static_cast<float>(placed.extent.x) + across) * static_cast<float>(tall);
      tallest = std::max(tallest, static_cast<std::int32_t>(placed.extent.y));
    }
    const std::int32_t reach =
        std::max(tallest, static_cast<std::int32_t>(std::sqrt(room / wrap_aspect)));
    _wrapped.resize(_placed.size());
    std::size_t next = 0; // the first column of those a column wraps into
    for (std::size_t column = 0; column < count; ++column) {
      std::size_t beside = 0;
      std::int32_t down = 0;
      for (std::size_t box = 0; box < _placed.size(); ++box) {
        if (_placed[box].column != column)
          continue;
        if (kept_under(box)) {
          _wrapped[box] = 0;
          continue;
        }
        const auto tall = static_cast<std::int32_t>(_placed[box].extent.y) + line_spacing;
        if (down > 0 && down + tall > reach) {
          ++beside;
          down = 0;
        }
        _wrapped[box] = next + beside;
        down += tall;
      }
      next += beside + 1;
    }
    for (std::size_t box = 0; box < _placed.size(); ++box)
      _placed[box].column = _wrapped[box];
    return next;
  }

  // The connections, their tracks, the channel above the columns pushing the boxes down,
  // and their turns. Where a person placed the boxes, they stay, as there is room above
  // them.
  void channels(const Boxes &boxes, glm::uvec2 cell, glm::ivec2 start, bool moved) {
    gather(boxes, cell);
    std::int32_t top = std::numeric_limits<std::int32_t>::max();
    std::int32_t bottom = std::numeric_limits<std::int32_t>::lowest();
    for (const Placed &placed : _placed) {
      top = std::min(top, placed.at.y);
      bottom = std::max(bottom, placed.at.y + static_cast<std::int32_t>(placed.extent.y));
    }
    const std::size_t tracks = assign(static_cast<float>(top + bottom) / 2.0f);
    const auto lane = static_cast<std::int32_t>(cell.x);
    const auto above = static_cast<std::int32_t>(tracks);
    const std::int32_t over = moved || above == 0 ? 0 : on_lines((above + 1) * lane);
    for (Placed &placed : _placed)
      placed.at.y += over;
    const float room = moved ? static_cast<float>((above + 1) * lane)
                             : static_cast<float>(top + over - start.y);
    lay_tracks(top + over, bottom + over, cell, room);
    turns(boxes, cell);
  }

  // Each track's height: those above the boxes a lane apart, or closer where the room
  // above them is less, the first the farthest from them; those below a lane apart, the
  // first the nearest.
  void lay_tracks(std::int32_t top, std::int32_t bottom, glm::uvec2 cell, float room) {
    const auto lane = static_cast<float>(cell.x);
    float above = 0.0f;
    for (const Wire &wire : _wires)
      if (wire.tracked && wire.above)
        above = std::max(above, static_cast<float>(wire.track + 1));
    const float step = std::min(lane, room / (above + 1.0f));
    for (const Wire &wire : _wires) {
      if (!wire.tracked)
        continue;
      const auto track = static_cast<float>(wire.track);
      const float at = wire.above
                           ? static_cast<float>(top) - (above - track + 0.5f) * step
                           : static_cast<float>(bottom) + (track + 1.0f) * lane;
      _lanes.push_back({.wire = wire.wire, .at = at});
    }
  }

  // The gaps each leg turns in, and a Wire a connection, tracked where a leg of it turns
  // in two gaps: to pass a column, or to run back.
  void gather(const Boxes &boxes, glm::uvec2 cell) {
    _wires.clear();
    for (std::size_t end = 0; end < _legs.size(); ++end) {
      Leg &leg = _legs[end];
      leg.out = _placed[leg.writer].column + 1;
      leg.in = _placed[leg.reader].column;
      const std::size_t wire = boxes.ends[end].wire;
      auto found = std::ranges::find(_wires, wire, &Wire::wire);
      if (found == _wires.end())
        found = _wires.insert(found,
                              {.wire = wire,
                               .from = leaves_at(boxes.ends[end], cell),
                               .first = leg.out,
                               .last = leg.out});
      if (leg.out != leg.in) {
        found->tracked = true;
        found->first = std::min({found->first, leg.out, leg.in});
        found->last = std::max({found->last, leg.out, leg.in});
      }
    }
  }

  // Each tracked connection in the channel nearer the height it leaves at, above the
  // columns or below them, the farther from the boxes the farther it leaves from them,
  // sharing a track with another whose span it does not meet. Returns how many tracks
  // lie above.
  std::size_t assign(float middle) {
    std::size_t tracks = 0;
    for (const bool above : {true, false}) {
      std::ranges::sort(_wires, [&](const Wire &a, const Wire &b) {
        return above ? a.from < b.from : a.from > b.from;
      });
      for (std::size_t at = 0; at < _wires.size(); ++at) {
        Wire &wire = _wires[at];
        if (!wire.tracked || (wire.from < middle) != above)
          continue;
        wire.above = above;
        const auto before = _wires.begin() + static_cast<std::ptrdiff_t>(at);
        while (std::any_of(_wires.begin(), before, [&](const Wire &other) {
          return other.tracked && other.above == above && other.track == wire.track &&
                 other.first <= wire.last && wire.first <= other.last;
        }))
          ++wire.track;
        if (above)
          tracks = std::max(tracks, wire.track + 1);
      }
    }
    return tracks;
  }

  // Each leg's turns: where it turns once, in its one gap from the height it leaves at
  // to its reader's; else in the gap after its writer to its track, and in the gap
  // before its reader from its track. A connection turns in a gap in one lane, which its
  // legs share, the lanes of each gap in the order before gives.
  void turns(const Boxes &boxes, glm::uvec2 cell) {
    _turning.clear();
    for (std::size_t end = 0; end < _legs.size(); ++end) {
      const Leg &leg = _legs[end];
      const std::size_t wire = boxes.ends[end].wire;
      const float from = leaves_at(boxes.ends[end], cell);
      const float to = arrives_at(boxes.ends[end], cell);
      if (leg.out == leg.in) {
        if (from != to)
          turn(wire, leg.out, {from, false}, {to, true});
        continue;
      }
      const float track = lane_at(wire, no_gap);
      const bool ahead = leg.in > leg.out;
      turn(wire, leg.out, {from, false}, {track, ahead});
      turn(wire, leg.in, {track, !ahead}, {to, true});
    }
    for (Turn &turned : _turning) {
      turned.left /= static_cast<float>(std::max(turned.lefts, 1u));
      turned.right /= static_cast<float>(std::max(turned.rights, 1u));
    }
    std::ranges::sort(_turning, before);
    for (const Turn &turned : _turning)
      _lanes.push_back({.wire = turned.wire, .gap = turned.gap});
  }

  // A gap's lanes in the order that crosses them the fewest: first those whose turns all
  // lie at its left, as where a curve running back turns, the narrower nearer the column
  // before; then those reached from the left and left for the right, one turning up the
  // further left the higher it comes from, one turning down the further right; then those
  // whose turns all lie at its right, the wider first.
  static bool before(const Turn &a, const Turn &b) {
    if (a.gap != b.gap)
      return a.gap < b.gap;
    if (side(a) != side(b))
      return side(a) < side(b);
    const float a_span = a.high - a.low;
    const float b_span = b.high - b.low;
    if (side(a) != 1)
      return side(a) == 0 ? a_span < b_span : a_span > b_span;
    const bool a_up = a.right < a.left;
    if (a_up != (b.right < b.left))
      return a_up;
    return a_up ? a.left < b.left : a.left > b.left;
  }

  // A height a lane is reached at, and whether at its right.
  struct Side {
    float y = 0.0f;
    bool right = false;
  };

  // A connection's turn in a gap, from one height to another, joined to its lane there.
  void turn(std::size_t wire, std::size_t gap, Side from, Side to) {
    auto found = std::ranges::find_if(_turning, [&](const Turn &turned) {
      return turned.wire == wire && turned.gap == gap;
    });
    if (found == _turning.end())
      found = _turning.insert(found,
                              {.wire = wire, .gap = gap, .low = from.y, .high = from.y});
    for (const Side &at : {from, to}) {
      (at.right ? found->right : found->left) += at.y;
      ++(at.right ? found->rights : found->lefts);
      found->low = std::min(found->low, at.y);
      found->high = std::max(found->high, at.y);
    }
  }

  // Its turns all at its left, reached from the left and left for the right, or all at
  // its right.
  static int side(const Turn &turn) {
    return turn.rights == 0 ? 0 : turn.lefts == 0 ? 2 : 1;
  }

  // Each gap as wide as a column's gap and its lanes, or before the first column and
  // after the last, its lanes with a lane either side; each column's left, on the
  // ground's next line; and each lane in the middle of its gap, a lane apart, in the
  // order its turns came.
  void widen(std::size_t count, glm::uvec2 cell, glm::ivec2 start) {
    const auto lane = static_cast<std::int32_t>(cell.x);
    const auto base = [&](std::size_t gap, bool laned) {
      return gap == 0 || gap == count ? (laned ? lane : 0)
                                      : static_cast<std::int32_t>(column_gap * cell.x);
    };
    _ins.assign(count + 1, 0);
    for (const Lane &placed : _lanes)
      if (placed.gap != no_gap)
        ++_ins[placed.gap];
    _gaps.assign(count + 1, 0);
    for (std::size_t gap = 0; gap <= count; ++gap)
      _gaps[gap] = base(gap, _ins[gap] != 0) + _ins[gap] * lane;
    _lefts.assign(count, 0);
    for (std::size_t column = 0; column < count; ++column) {
      const std::int32_t left =
          column == 0 ? start.x : _lefts[column - 1] + _widths[column - 1];
      _lefts[column] = on_lines(left + _gaps[column]);
    }
    _ins.assign(count + 1, 0);
    for (Lane &placed : _lanes)
      if (placed.gap != no_gap) {
        const std::size_t gap = placed.gap;
        const std::int32_t left = gap == 0 ? start.x : _lefts[gap - 1] + _widths[gap - 1];
        // What the column after it moved right to start on a line widens the gap.
        const std::int32_t wider = gap < count ? _lefts[gap] - left - _gaps[gap] : 0;
        const std::int32_t middle = left + (base(gap, true) + wider) / 2;
        placed.at = static_cast<float>(middle + lane * _ins[gap]++) +
                    static_cast<float>(lane) / 2.0f;
      }
  }

  // The heights a curve leaves its writer at and reaches its reader at: its ports'.
  float leaves_at(const End &end, glm::uvec2 cell) const {
    return static_cast<float>(_placed[end.from].at.y) +
           row_in(end.from, end.from_row, cell);
  }
  float arrives_at(const End &end, glm::uvec2 cell) const {
    return static_cast<float>(_placed[end.to].at.y) + row_in(end.to, end.to_row, cell);
  }

  float lane_at(std::size_t wire, std::size_t gap) const {
    const auto found = std::ranges::find_if(
        _lanes, [&](const Lane &lane) { return lane.wire == wire && lane.gap == gap; });
    return found == _lanes.end() ? 0.0f : found->at;
  }

  // Each end's waypoints: from its writer's port through its lanes and along its track to
  // its reader's.
  void route(const Boxes &boxes, glm::uvec2 cell) {
    _routes.assign(boxes.ends.size(), {});
    _waypoints.clear();
    for (std::size_t end = 0; end < boxes.ends.size(); ++end) {
      const std::size_t first = _waypoints.size();
      const End &ends = boxes.ends[end];
      const Leg &leg = _legs[end];
      const glm::vec2 from = port(ends.from, ends.from_row, true, cell);
      const glm::vec2 to = port(ends.to, ends.to_row, false, cell);
      add(from, first);
      if (leg.out == leg.in && from.y != to.y) {
        const float across = lane_at(ends.wire, leg.out);
        add({across, from.y}, first);
        add({across, to.y}, first);
      } else if (leg.out != leg.in) {
        const float track = lane_at(ends.wire, no_gap);
        const float out = lane_at(ends.wire, leg.out);
        const float in = lane_at(ends.wire, leg.in);
        add({out, from.y}, first);
        add({out, track}, first);
        add({in, track}, first);
        add({in, to.y}, first);
      }
      add(to, first);
      _routes[end] = {.first = first, .count = _waypoints.size() - first};
    }
  }

  // The middle of a box's port row, at its left edge or its right.
  glm::vec2 port(std::size_t box, std::size_t row, bool right, glm::uvec2 cell) const {
    const Placed &placed = _placed[box];
    const float across = right ? static_cast<float>(placed.extent.x) : 0.0f;
    return glm::vec2(placed.at) + glm::vec2(across, row_in(box, row, cell));
  }

  // A waypoint after the route's last, merged with it where it adds no turn: the same
  // place, or on along the same straight line.
  void add(glm::vec2 point, std::size_t first) {
    const std::size_t count = _waypoints.size() - first;
    if (count > 0 && _waypoints.back() == point)
      return;
    if (count > 1) {
      const glm::vec2 one = _waypoints.back() - _waypoints[_waypoints.size() - 2];
      const glm::vec2 two = point - _waypoints.back();
      if ((one.y == 0.0f && two.y == 0.0f && (one.x > 0.0f) == (two.x > 0.0f)) ||
          (one.x == 0.0f && two.x == 0.0f && (one.y > 0.0f) == (two.y > 0.0f))) {
        _waypoints.back() = point;
        return;
      }
    }
    _waypoints.push_back(point);
  }

  std::vector<Placed> _placed;
  glm::uvec2 _scrolled{};        // the lines of a file a box lists, across and down
  std::span<const Shows> _shows; // by box, what each shows under its rows, as laid out
  std::vector<Leg> _legs;        // by end
  std::vector<Walk> _walked;
  std::vector<Lane> _lanes;
  std::vector<Route> _routes;
  std::vector<glm::vec2> _waypoints;
  // Each column's width, left and next row, each gap's
  // width and the lanes placed in it so far, and the connections and turns there.
  std::vector<std::int32_t> _widths;
  std::vector<std::int32_t> _lefts;
  std::vector<std::int32_t> _downs;
  std::vector<std::int32_t> _gaps;
  std::vector<std::int32_t> _ins;
  std::vector<std::size_t> _sorted; // the boxes, left to right, where a person placed any
  std::vector<std::size_t> _wrapped; // by box, the column it wraps into
  std::vector<Wire> _wires;
  std::vector<Turn> _turning;
};

} // namespace
