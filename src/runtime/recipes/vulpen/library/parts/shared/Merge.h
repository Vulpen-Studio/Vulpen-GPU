#pragma once

#include "shared/Differs.h"
#include "shared/Edit.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A file two change at once, a person typing in an editor and an agent or another program
// writing it: what the other wrote comes into the text typed so far, by rows, so neither
// is lost, and rows both changed stay as typed and are told apart from the rest.
namespace {

// "Look not every man on his own things, but every man also on the things of others."
// Philippians 2:4

// Whether two changes of one text are of the same rows: both take out one, both put rows
// in at one place, or the one puts rows in among those the other takes out.
inline bool meets(const Hunk &one, const Hunk &other) {
  if (one.was == one.was_end && other.was == other.was_end)
    return one.was == other.was;
  return one.was < other.was_end && other.was < one.was_end;
}

// Where a row is once the changes are made: with its text, or for one that went, among
// the rows in its place, as far down them as it was.
inline std::size_t row_after(std::span<const Hunk> hunks, std::size_t row) {
  std::size_t now = row;
  for (const Hunk &hunk : hunks) {
    if (hunk.was > row)
      break;
    now = hunk.was_end <= row
              ? row - hunk.was_end + hunk.now_end
              : hunk.now + std::min(row - hunk.was,
                                    hunk.now_end - std::min(hunk.now + 1, hunk.now_end));
  }
  return now;
}

// Of the rows both changed, those the text and the file still hold differently: once the
// text holds the file's there again, a save loses nothing.
inline void settle(std::vector<Hunk> &clashes, std::span<const Hunk> unsaved) {
  std::erase_if(clashes, [&](const Hunk &clash) {
    return std::ranges::none_of(unsaved,
                                [&](const Hunk &hunk) { return meets(clash, hunk); });
  });
}

// A file changed from was to now while it was typed in: the changes of rows the text
// holds as they were are made in it too, as one edit to take back, the caret and the
// selection staying with their rows; it hands on those, from the text's rows as they were
// to the rows as they are. Rows changed there that were typed in too stay as typed, but
// where both made one change of them, and join the clashes, each the file's rows as was;
// those there before go with their rows. Taking the edit back, or making it again, goes
// to its rows, as a person looking elsewhere would not see them go.
inline std::vector<Hunk> take_in(Edited &document,
                                 std::span<const std::string> was,
                                 std::span<const std::string> now,
                                 std::vector<Hunk> &clashes) {
  using Rows = std::vector<std::string_view>;
  const Rows typed(document.lines.begin(), document.lines.end());
  const Rows file(now.begin(), now.end());
  const Rows before(was.begin(), was.end());
  const std::vector<Hunk> own = differing(before, typed);
  const std::vector<Hunk> theirs = differing(before, file);
  for (Hunk &clash : clashes)
    clash = {.was = row_after(theirs, clash.was),
             .was_end = row_after(theirs, clash.was_end)};
  std::vector<Hunk> taken; // now the file's rows, till the text holds them
  for (const Hunk &hunk : theirs) {
    const auto met =
        std::ranges::find_if(own, [&](const Hunk &each) { return meets(each, hunk); });
    if (met == own.end()) {
      const std::size_t at = row_after(own, hunk.was);
      taken.push_back({at, at + hunk.was_end - hunk.was, hunk.now, hunk.now_end});
    } else if (met->was != hunk.was || met->was_end != hunk.was_end ||
               !std::ranges::equal(
                   std::span(typed).subspan(met->now, met->now_end - met->now),
                   std::span(file).subspan(hunk.now, hunk.now_end - hunk.now))) {
      clashes.push_back({.was = hunk.now, .was_end = hunk.now_end});
    }
  }
  if (!taken.empty()) {
    const auto row = [&](std::size_t at) {
      return document.lines.begin() + static_cast<std::ptrdiff_t>(at);
    };
    const std::size_t rows = document.lines.size();
    const std::size_t first = taken.front().was;
    const Spot went = at(document, first, 0);
    Change change{.first = first,
                  .before =
                      std::vector<std::string>(row(first), row(taken.back().was_end))};
    std::vector<std::string> lines;
    std::size_t from = 0;
    for (Hunk &hunk : taken) {
      lines.insert(
          lines.end(), std::move_iterator(row(from)), std::move_iterator(row(hunk.was)));
      const std::span<const std::string> put =
          now.subspan(hunk.now, hunk.now_end - hunk.now);
      hunk.now = lines.size();
      lines.insert(lines.end(), put.begin(), put.end());
      hunk.now_end = lines.size();
      from = hunk.was_end;
    }
    lines.insert(
        lines.end(), std::move_iterator(row(from)), std::move_iterator(row(rows)));
    document.lines = std::move(lines);
    for (Spot *const spot : {&document.caret, &document.anchor})
      *spot = at(document, row_after(taken, spot->row), spot->column);
    keep(document, std::move(change), rows, {});
    Change &kept = document.undone.back();
    kept.caret_before = kept.anchor_before = went;
    kept.caret_after = kept.anchor_after = at(document, first, 0);
    document.restyle = true;
  }
  document.changed = !std::ranges::equal(document.lines, now);
  document.saved =
      document.changed ? std::nullopt : std::optional(document.undone.size());
  return taken;
}

// Changes of a text as git's diff shows them: each under where it is in both, counted
// from one, its rows gone after a - and those in their place after a +, with so many rows
// alike around it after a blank. A run of no rows is named by the row before it.
inline std::string told(std::span<const std::string_view> was,
                        std::span<const std::string_view> now,
                        std::span<const Hunk> hunks,
                        std::size_t around) {
  std::string text;
  const auto add = [&](std::string_view mark,
                       std::span<const std::string_view> rows,
                       std::size_t from,
                       std::size_t to) {
    for (; from < to; ++from)
      text.append(mark).append(rows[from]).append(1, '\n');
  };
  const auto place = [](std::size_t from, std::size_t to) {
    return std::format("{},{}", from == to ? from : from + 1, to - from);
  };
  for (const Hunk &hunk : hunks) {
    const std::size_t above = std::min({around, hunk.was, hunk.now});
    const std::size_t below =
        std::min({around, was.size() - hunk.was_end, now.size() - hunk.now_end});
    text += std::format("@@ -{} +{} @@\n",
                        place(hunk.was - above, hunk.was_end + below),
                        place(hunk.now - above, hunk.now_end + below));
    add(" ", now, hunk.now - above, hunk.now);
    add("-", was, hunk.was, hunk.was_end);
    add("+", now, hunk.now, hunk.now_end);
    add(" ", now, hunk.now_end, hunk.now_end + below);
  }
  return text;
}

} // namespace
