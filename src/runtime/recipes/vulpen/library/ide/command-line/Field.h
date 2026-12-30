#pragma once

#include "Rows.h"
#include "shared/Scroll.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only CommandLine.cpp includes this header, so what it holds stays in the unnamed
// namespace of the one file that builds the part, as the class does: the line typed, as
// it wraps in the field, with its edits and its search.
namespace {

// "And it shall come to pass, that before they call, I will answer; and while they are
// yet speaking, I will hear." Isaiah 65:24

// A line typed, as an edit found it: its text and where its caret was.
struct Line {
  std::string text;
  std::size_t caret = 0;
};

// The line typed as the field's rows, each of its lines wrapped to so many columns, as a
// field for words wraps them; into rows, whose room is reused (CPP10). From a place in
// it, as past a head the field shows beside the prompt.
void wrap(std::string_view text,
          std::size_t columns,
          std::vector<Wrapped> &rows,
          std::size_t start = 0) {
  rows.clear();
  const std::size_t room = std::max<std::size_t>(columns, 1);
  for (std::size_t at = start;;) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    std::size_t from = at;
    while (end - from > room) {
      const std::size_t to = wrap_end(text, from, room);
      rows.push_back({from, to, false});
      from = to;
    }
    rows.push_back({from, end, true});
    if (end == text.size())
      return;
    at = end + 1;
  }
}

// The last place of a field's row a caret may stand: its end, or before the blank or
// character a wrap ends it with, which the next row's start stands for.
std::size_t last_place(const Wrapped &row) {
  return row.ends || row.to == row.from ? row.to : row.to - 1;
}

// The row of the line typed around a place: from the line break before it to the one
// after it, however the field wraps it, as a paragraph in a .md file runs on until a
// line break ends it. A place on a line break is at the end of the row before it.
std::pair<std::size_t, std::size_t> row_around(std::string_view text, std::size_t at) {
  const std::size_t before = at == 0 ? std::string_view::npos : text.rfind('\n', at - 1);
  return {before == std::string_view::npos ? 0 : before + 1,
          std::min(text.find('\n', at), text.size())};
}

// What each tab of a terminal keeps of the line typed in it: the line and its caret, as
// it wraps in the field, its edits, and its search.
struct Field {
  std::string line;
  std::size_t caret = 0;
  // Where the selection of the line starts, the caret at its other end; none for none.
  std::optional<std::size_t> from;
  // The line as it wraps in the field, the rows the field shows, and the caret, the size
  // of the line and how many rows showed when it last followed the caret.
  struct Followed {
    std::size_t caret = 0;
    std::size_t size = 0;
    std::size_t shown = 0;

    bool operator==(const Followed &) const = default;
  };
  std::vector<Wrapped> wrapped{Wrapped{}};
  Scroll scroll;
  Followed followed;
  std::size_t first = 0; // the first character of the line shown
  std::string drafted;   // the line as its file keeps it, none for none
  // The line before each edit, and before each taken back, the newest last; and whether
  // the last edit typed, and where it left the caret, so the next typed there joins it.
  std::vector<Line> undone;
  std::vector<Line> redone;
  bool typing = false;
  std::size_t typed_to = 0;
  std::string draft; // the line being typed when up first recalled one
  // A search: whether the line is one, the line typed it set aside, the words searched
  // for last, and where they were found last, which the next find goes on from.
  bool finding = false;
  std::string set_aside;
  std::string words;
  std::optional<Mark> found;
};

} // namespace
