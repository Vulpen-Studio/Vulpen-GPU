#pragma once

#include "runtime/Text.h"
#include "runtime/View.h"
#include "shared/Syntax.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does.
namespace {

// "Thy word is a lamp unto my feet, and a light unto my path." Psalm 119:105

// A row of a file's code a box shows behind its own rows: its text, and each run of it in
// one role of the editor's, by the column it starts at, in order.
struct CodeRow {
  std::string text;
  std::vector<std::pair<std::size_t, std::uint32_t>> runs;
};

// The rows a range names, counted from 1, both ends in.
struct RowRange {
  std::size_t first = 1;
  std::size_t last = 0;
};

// The rows a file given no range shows from its first, more than a box holds.
constexpr std::size_t code_most = 64;
// What follows a file's path in the previews param before its range.
constexpr char range_mark = ':';

// A range as a line gives it, as 3-8, or one row, as 12; throws naming what it takes
// (A02).
RowRange range_of(std::string_view word) {
  const auto refused = [&] {
    return std::runtime_error(std::format(
        "{} is no range of rows: rows count from 1, as 3-8, or one, as 12", word));
  };
  const auto number = [&](std::string_view digits) {
    const std::size_t value = VP::number_in<std::size_t>(digits).value_or(0);
    if (value == 0)
      throw refused();
    return value;
  };
  const std::size_t dash = word.find('-');
  const RowRange range{.first = number(word.substr(0, dash)),
                       .last = dash == std::string_view::npos
                                   ? number(word)
                                   : number(word.substr(dash + 1))};
  if (range.last < range.first)
    throw refused();
  return range;
}

// A previews entry that names a file, by the / its path holds, as an image's node.port
// holds none: the path, and the range after range_mark, if any.
std::pair<std::string_view, std::optional<std::string_view>>
file_entry(std::string_view entry) {
  const std::size_t mark = entry.rfind(range_mark);
  if (mark == std::string_view::npos || mark < entry.rfind('/'))
    return {entry, std::nullopt};
  return {entry.substr(0, mark), entry.substr(mark + 1)};
}

// The view a previews entry is of, by the name before its first range_mark, as
// inner:sim/Sim.comp, and the entry without it; no name for one of the view the graph's
// desk is for. A path holds a / before its range, and an image's node.port holds no mark,
// so neither reads as a view.
std::pair<std::string_view, std::string_view> view_entry(std::string_view entry) {
  const std::size_t mark = entry.find(range_mark);
  if (mark == std::string_view::npos || mark > entry.find('/'))
    return {{}, entry};
  return {entry.substr(0, mark), entry.substr(mark + 1)};
}

// The node a file of a view is of, by its path from the view's folder: its folder's path,
// dotted (RV08), or the top node's for a file beside the manifest, as ./Glow.frag.
std::string node_of_file(std::string_view path) {
  std::string node =
      std::filesystem::path(path).lexically_normal().parent_path().generic_string();
  if (node.empty())
    return std::string(VP::top_node);
  std::ranges::replace(node, '/', '.');
  return node;
}

// A file of a view as a previews entry names it, by its path from the view's folder: one
// beside the manifest after ./, so every file's entry holds a /, as no image's does.
std::string entry_path(const std::filesystem::path &file) {
  const std::filesystem::path normal = file.lexically_normal();
  return (normal.has_parent_path() ? normal : "." / normal).generic_string();
}

// The rows a file's text holds, as code_rows counts them: one more than its line breaks.
std::size_t row_count(std::string_view text) {
  return static_cast<std::size_t>(std::ranges::count(text, '\n')) + 1;
}

// The rows of a file a range names, as many as code_most from its first without one, each
// in the runs the editor colours it in, those of one role after another one run, as each
// costs a Label; the rows before are scanned too, so a comment one opens runs on into the
// range. A tab shows as a blank, so each run keeps its column.
std::vector<CodeRow>
code_rows(std::string_view text, std::string_view path, std::optional<RowRange> asked) {
  const RowRange range = asked.value_or(RowRange{.first = 1, .last = code_most});
  const Syntax syntax = syntax_of(path);
  Open open = Open::none;
  std::vector<CodeRow> rows;
  std::size_t at = 0;
  for (std::size_t number = 1; at <= text.size() && number <= range.last; ++number) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    std::string_view row = text.substr(at, end - at);
    if (row.ends_with('\r'))
      row.remove_suffix(1);
    CodeRow *const kept = number >= range.first
                              ? &rows.emplace_back(CodeRow{.text = std::string(row)})
                              : nullptr;
    open =
        scan(row, syntax, open, [&](std::size_t from, std::size_t, std::uint32_t role) {
          if (kept && (kept->runs.empty() || kept->runs.back().second != role))
            kept->runs.emplace_back(from, role);
        });
    if (kept)
      std::ranges::replace(kept->text, '\t', ' ');
    at = end + 1;
  }
  return rows;
}

// The lines of a view's manifest from its first section, past the comment that heads it,
// to the last that holds anything, and the first one's number, counted from 1.
struct Lines {
  std::vector<CodeRow> rows;
  std::size_t first = 1;
};

Lines manifest_lines(std::string_view text) {
  const std::size_t section = text.starts_with('[') ? 0 : text.find("\n[") + 1;
  Lines lines{.rows = {}, .first = row_count(text.substr(0, section))};
  lines.rows = code_rows(
      text, "view.vlp", RowRange{.first = lines.first, .last = row_count(text)});
  while (!lines.rows.empty() &&
         lines.rows.back().text.find_first_not_of(' ') == std::string::npos)
    lines.rows.pop_back();
  return lines;
}

} // namespace
