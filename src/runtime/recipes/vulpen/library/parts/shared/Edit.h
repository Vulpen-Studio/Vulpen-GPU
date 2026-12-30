#pragma once

#include "shared/Words.h"

#include <algorithm>
#include <compare>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "I, even I, am he that blotteth out thy transgressions for mine own sake, and will not
// remember thy sins." Isaiah 43:25

// Text as it is typed: its rows, the caret, the selection and the edits to take back,
// and what a key or typed text changes of them, apart from where it shows and what file
// it is, so the editing is written once (C02) and a case can drive it with no editor.

// A place in a text: a row, and the byte of it where a character starts.
struct Spot {
  std::size_t row = 0;
  std::size_t column = 0;

  auto operator<=>(const Spot &) const = default;
};

// An edit, as control with z takes it back and control with shift and z makes it again:
// from the row first on, the rows it changed as they were and as it left them, and the
// caret and the selection's start before it and after it; whether it is characters typed,
// which the next typed at its end joins.
struct Change {
  std::size_t first = 0;
  std::vector<std::string> before;
  std::vector<std::string> after;
  Spot caret_before;
  Spot anchor_before;
  Spot caret_after;
  Spot anchor_after;
  bool typed = false;
};

// The text typed so far, never without a row: its caret, where the selection starts, the
// caret itself for none, and its edits.
struct Edited {
  std::vector<std::string> lines{std::string()};
  Spot caret;
  Spot anchor;
  bool changed = false;       // since it was opened or last written
  bool restyle = true;        // an edit came since what shows it was found
  std::vector<Change> undone; // the edits so far, the newest last
  std::vector<Change> redone; // those taken back since, the newest last
  // How many edits undone held as the text was read or last written, so changed says
  // whether it differs from that; none once that text can come back no more.
  std::optional<std::size_t> saved = 0;
};

constexpr std::size_t indent = 2; // Tab types spaces to a multiple of this column
// The edits a text keeps to take back, and the rows they hold together, the oldest going
// past either, but never the newest, so memory stays bounded (A03) where a large file is
// written again and again while it is open too.
constexpr std::size_t undo_room = 1000;
constexpr std::size_t undo_rows = 1 << 18;

inline std::pair<Spot, Spot> selection(const Edited &document) {
  return std::minmax(document.caret, document.anchor);
}

// Where the character before a spot starts; the line before's end at a row's start.
inline Spot before(const Edited &document, Spot spot) {
  if (spot.column == 0)
    return spot.row == 0 ? spot : Spot{spot.row - 1, document.lines[spot.row - 1].size()};
  return {spot.row, character_start(document.lines[spot.row], spot.column - 1)};
}

// Where the character after a spot starts; the next line's start at a row's end.
inline Spot after(const Edited &document, Spot spot) {
  const std::string &line = document.lines[spot.row];
  if (spot.column == line.size())
    return spot.row + 1 == document.lines.size() ? spot : Spot{spot.row + 1, 0};
  return {spot.row, character_end(line, spot.column)};
}

// The spot nearest a row and a column that the text holds, at a character's start.
inline Spot at(const Edited &document, std::size_t row, std::size_t column) {
  row = std::min(row, document.lines.size() - 1);
  return {row, character_start(document.lines[row], column)};
}

// Takes out the text between two spots, joining their rows, and leaves the caret there.
inline void erase(Edited &document, Spot from, Spot to) {
  document.caret = document.anchor = from;
  if (from == to)
    return;
  std::vector<std::string> &lines = document.lines;
  const std::string rest = lines[to.row].substr(to.column);
  lines[from.row].erase(from.column).append(rest);
  lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(from.row) + 1,
              lines.begin() + static_cast<std::ptrdiff_t>(to.row) + 1);
  document.changed = document.restyle = true;
}

// The rows an edit at the caret or of the selection may change, as they are before it:
// the selection's and the caret's, and a row either side, for a break it takes out.
inline Change before_edit(const Edited &document) {
  const auto [from, to] = selection(document);
  const std::size_t low = std::min(from.row, document.caret.row);
  const std::size_t first = low == 0 ? 0 : low - 1;
  const std::size_t last =
      std::min(std::max(to.row, document.caret.row) + 1, document.lines.size() - 1);
  const auto row = document.lines.begin() + static_cast<std::ptrdiff_t>(first);
  return {.first = first,
          .before = std::vector<std::string>(
              row, row + static_cast<std::ptrdiff_t>(last - first) + 1),
          .caret_before = document.caret,
          .anchor_before = document.anchor};
}

// The edit since before_edit, kept to take back, unless it changed nothing, as a copy;
// rows: as many as the text held before it. Characters typed join those typed just
// before them while the caret stayed where those left it, and no blank starts a word,
// so a word goes back at once; never past the text as saved, so changed follows.
inline void
keep(Edited &document, Change change, std::size_t rows, std::string_view typed) {
  const std::size_t count = change.before.size() + document.lines.size() - rows;
  const auto from = document.lines.begin() + static_cast<std::ptrdiff_t>(change.first);
  if (count == change.before.size() &&
      std::equal(change.before.begin(), change.before.end(), from))
    return;
  change.after.assign(from, from + static_cast<std::ptrdiff_t>(count));
  change.caret_after = document.caret;
  change.anchor_after = document.anchor;
  change.typed = !typed.empty();
  std::vector<Change> &undone = document.undone;
  // An edit lets go of those taken back before it, one typed on to a word too, or making
  // one again would write over it (F-369); and of the text as saved, where it was one.
  if (document.saved && *document.saved > undone.size())
    document.saved.reset();
  document.redone.clear();
  if (change.typed && !undone.empty() && undone.back().typed && typed.front() != ' ' &&
      undone.back().caret_after == change.caret_before &&
      undone.back().first == change.first &&
      undone.back().after.size() == change.before.size() &&
      document.saved != undone.size()) {
    undone.back().after = std::move(change.after);
    undone.back().caret_after = change.caret_after;
    undone.back().anchor_after = change.anchor_after;
    return;
  }
  undone.push_back(std::move(change));
  const auto rows_of = [](const Change &each) {
    return each.before.size() + each.after.size();
  };
  std::size_t held = 0;
  for (const Change &each : undone)
    held += rows_of(each);
  std::size_t gone = 0;
  for (;
       undone.size() - gone > undo_room || (held > undo_rows && gone + 1 < undone.size());
       ++gone)
    held -= rows_of(undone[gone]);
  if (gone == 0)
    return;
  undone.erase(undone.begin(), undone.begin() + static_cast<std::ptrdiff_t>(gone));
  document.saved = document.saved && *document.saved >= gone
                       ? std::optional<std::size_t>(*document.saved - gone)
                       : std::nullopt;
}

// The last edit taken back, or with again the last taken back made again, the caret and
// the selection where they were then.
inline void undo(Edited &document, bool again) {
  std::vector<Change> &from = again ? document.redone : document.undone;
  std::vector<Change> &to = again ? document.undone : document.redone;
  if (from.empty())
    return;
  Change &change = from.back();
  const auto at = static_cast<std::ptrdiff_t>(change.first);
  const std::vector<std::string> &now = again ? change.before : change.after;
  const std::vector<std::string> &then = again ? change.after : change.before;
  const auto rows = document.lines.begin() + at;
  document.lines.erase(rows, rows + static_cast<std::ptrdiff_t>(now.size()));
  document.lines.insert(document.lines.begin() + at, then.begin(), then.end());
  document.caret = again ? change.caret_after : change.caret_before;
  document.anchor = again ? change.anchor_after : change.anchor_before;
  to.push_back(std::move(change));
  from.pop_back();
  document.changed = document.saved != document.undone.size();
  document.restyle = true;
}

// The selection as text, a break between its rows, as a copy takes it.
inline std::string selected(const Edited &document) {
  const auto [from, to] = selection(document);
  if (from.row == to.row)
    return document.lines[from.row].substr(from.column, to.column - from.column);
  std::string text = document.lines[from.row].substr(from.column);
  for (std::size_t row = from.row + 1; row < to.row; ++row)
    text.append(1, '\n').append(document.lines[row]);
  return text.append(1, '\n').append(document.lines[to.row], 0, to.column);
}

// What follows the caret goes down a row, behind the first spaces of the row it was on.
inline void break_row(Edited &document, std::size_t spaces) {
  const Spot caret = document.caret;
  std::string &line = document.lines[caret.row];
  std::string below = line.substr(0, spaces) + line.substr(caret.column);
  line.erase(caret.column);
  document.lines.insert(document.lines.begin() + static_cast<std::ptrdiff_t>(caret.row) +
                            1,
                        std::move(below));
  document.caret = document.anchor = {caret.row + 1, spaces};
  document.changed = document.restyle = true;
}

// Text typed or pasted at the caret, in place of the selection; each break in it, as a
// file from another system ends a line too, starts a row. Text that puts nothing in, as
// a return alone, changes nothing.
inline void insert(Edited &document, std::string_view text) {
  const auto [from, to] = selection(document);
  erase(document, from, to);
  for (std::size_t end = text.find('\n');; end = text.find('\n')) {
    const std::string_view line = text.substr(0, end);
    const std::string_view kept =
        line.ends_with('\r') ? line.substr(0, line.size() - 1) : line;
    document.lines[document.caret.row].insert(document.caret.column, kept);
    document.caret.column += kept.size();
    if (!kept.empty())
      document.changed = document.restyle = true;
    if (end == std::string_view::npos)
      break;
    break_row(document, 0);
    text.remove_prefix(end + 1);
  }
  document.anchor = document.caret;
}

// Enter: what follows the caret goes down a row, behind the spaces the row starts with,
// so a block of code keeps its indent.
inline void split(Edited &document) {
  const auto [from, to] = selection(document);
  erase(document, from, to);
  const std::string &line = document.lines[document.caret.row];
  break_row(document, std::min(line.find_first_not_of(' '), document.caret.column));
}

// A key that changes the text: a break, an indent, or the selection or a character gone;
// with control, backspace takes the word before the caret, or at a row's start its break,
// and delete the word after it, or at a row's end its break.
inline bool changed_by(Edited &document, std::string_view key, bool control) {
  const auto [from, to] = selection(document);
  const Spot caret = document.caret;
  const std::string &row = document.lines[caret.row];
  if (key == "enter")
    split(document);
  else if (key == "tab")
    insert(document, std::string(indent - from.column % indent, ' '));
  else if ((key == "backspace" || key == "delete") && from != to)
    erase(document, from, to);
  else if (key == "backspace" && control && caret.column > 0)
    erase(document, {caret.row, word_before(row, caret.column)}, caret);
  else if (key == "delete" && control && caret.column < row.size())
    erase(document, caret, {caret.row, word_after(row, caret.column)});
  else if (key == "backspace")
    erase(document, before(document, caret), caret);
  else if (key == "delete")
    erase(document, caret, after(document, caret));
  else
    return false;
  return true;
}

} // namespace
