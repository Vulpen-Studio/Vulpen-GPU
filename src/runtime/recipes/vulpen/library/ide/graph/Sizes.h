#pragma once

#include "Arranged.h"
#include "Boxes.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

// Only Layout.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the graph's class does: how large each box is,
// which of its rows show and where in it, and the preview under them.
namespace {

// "Till we all come in the unity of the faith, and of the knowledge of the Son of God,
// unto a perfect man, unto the measure of the stature of the fulness of Christ:"
// Ephesians 4:13

constexpr std::int32_t pad = 4;         // in pixels, above and below a box's rows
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
// A line of the ground every so many pixels of the graph at zoom 1, which its shaders
// draw as its C++ hands them this, which the graph lays its boxes out on, and which a box
// moved and a corner pulled snap to.
constexpr std::int32_t line_spacing = 24;

// A length from a line to the line at its end or past it, so what the graph alone lays
// out starts and ends on the ground's lines, holding what it must.
constexpr std::int32_t on_lines(std::int32_t length) {
  return (length + line_spacing - 1) / line_spacing * line_spacing;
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

// How tall the rows' part of a box as tall as total may be with a preview under it, as
// its divider snaps: its name and at least one row, at most as tall as every row needs,
// whole rows each, and a preview of preview_least rows left under them. The nearest of
// those to a height.
std::int32_t
split_near(std::int32_t natural, std::int32_t total, float height, glm::uvec2 cell) {
  const auto row = static_cast<float>(cell.y);
  const auto fewest = static_cast<std::int32_t>(2 * cell.y) + 2 * pad;
  const auto most = std::max(
      fewest,
      std::min(natural, total - static_cast<std::int32_t>(preview_least * cell.y)));
  const float rows = std::round((height - 2.0f * static_cast<float>(pad)) / row);
  return std::clamp(static_cast<std::int32_t>(rows * row) + 2 * pad, fewest, most);
}

// Whether a box lists rows that do not show, which one row then stands for.
bool cuts(const Placed &placed) {
  return placed.past + placed.more != 0;
}

// How many rows a box shows below its name: its own, those it lists that show, one for
// the rest, and those after them.
std::size_t shown_rows(const Placed &placed) {
  return placed.list_from + placed.listed + (cuts(placed) ? 1 : 0) + placed.after;
}

// The row a box shows at a place below its name; more_row for the row standing for the
// rest.
std::size_t row_at(const Placed &placed, std::size_t slot) {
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
std::size_t slot_of(const Placed &placed, std::size_t row) {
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
std::int32_t rows_end(const Placed &placed, glm::uvec2 cell) {
  return static_cast<std::int32_t>((1 + shown_rows(placed)) * cell.y) + 2 * pad;
}

// The middle of a box's row from its top, the row standing for the rest for one it lists
// past those it shows, or of its last row shown where it is made smaller than its rows,
// above its preview, so a curve to a row cut off lands on the box; never above its
// name's.
float row_in(const Placed &placed, std::size_t row, glm::uvec2 cell) {
  const float last = static_cast<float>(placed.split) - static_cast<float>(pad) -
                     static_cast<float>(cell.y) / 2.0f;
  return std::min(row_y(slot_of(placed, row), cell),
                  std::max(row_y(title_row, cell), last));
}

// The lines a file's box lists, as far down and across as they are scrolled, no farther
// than its last line and the end of its longest; how wide it starts is as unscrolled,
// so it keeps its size as they scroll.
void scroll(Placed &placed,
            std::span<const BoxRow> rows,
            glm::uvec2 scrolled,
            glm::uvec2 cell) {
  std::size_t longest = 0;
  for (const BoxRow &row : rows)
    longest = std::max(longest, row.text.size());
  const std::size_t room =
      placed.extent.x / cell.x - std::min(placed.extent.x / cell.x, 2u * name_margin);
  placed.across_most = longest - std::min(longest, room);
  placed.across = std::min<std::size_t>(scrolled.x, placed.across_most);
  if (placed.listed != 0)
    placed.past = std::min<std::size_t>(scrolled.y, placed.more);
  placed.more -= placed.past;
}

// A preview under a box's rows: as tall as a person made it, or as it starts, an
// image's as preview_aspect of the box's width, a file's as the rows it shows; the box
// grows by it, so its rows keep their room.
void under_rows(Placed &placed,
                const Shows &wants,
                std::optional<std::int32_t> kept,
                glm::uvec2 cell) {
  const auto least = static_cast<std::int32_t>(preview_least * cell.y);
  const std::int32_t starts =
      wants.image ? on_lines(static_cast<std::int32_t>(
                        std::round(static_cast<float>(placed.extent.x) * preview_aspect)))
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
void list_in(Placed &placed, std::size_t listed, glm::uvec2 cell) {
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

// A box's own size: as wide as its widest row with a cell either side, and as tall as
// its rows with pad above and below them, each to the ground's next line, so the box
// fits its content and the lines; or as a person made it, larger or smaller, down to
// least_cells, what its rows lack cut where it ends.
Placed size(const Boxes &boxes,
            std::size_t box,
            const Arranged &arranged,
            const Shows &wants,
            glm::uvec2 scrolled,
            glm::uvec2 cell) {
  const auto margin = static_cast<std::int32_t>(name_margin * cell.x);
  const Box &shown = boxes.boxes[box];
  const std::span<const BoxRow> rows = rows_in(boxes, box);
  Placed placed;
  placed.list_from = shown.list_from;
  placed.listed = std::min(shown.listed, shown.lines ? line_room : listed_room);
  placed.more = shown.listed - placed.listed;
  placed.after = shown.rows - shown.list_from - shown.listed;
  // Each row as wide as the mark at what a preview shows, which may be any of them.
  const std::size_t marked = wants.any() ? shown_mark : 0;
  // Its name and, two cells after it, how often it runs, whether the layer saying so
  // shows or not, so turning that layer on and off moves no box.
  const std::size_t counted = shown.count.empty() ? 0 : shown.count.size() + 2;
  std::size_t widest = std::max(shown.title.size() + counted + marked,
                                std::min(wants.columns, line_columns));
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
  placed.natural = glm::uvec2(on_lines(text), on_lines(rows_end(placed, cell)));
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
    scroll(placed, rows, scrolled, cell);
  placed.split = static_cast<std::int32_t>(placed.extent.y);
  if (wants.any())
    under_rows(placed,
               wants,
               kept == arranged.previews.end() ? std::nullopt
                                               : std::optional(kept->second.y),
               cell);
  return placed;
}

} // namespace
