#pragma once

#include "contracts/Palette.h"
#include "contracts/Relation.h"
#include "runtime/Text.h"
#include "runtime/View.h"
#include "shared/Syntax.h"
#include "Layers.h"

#include <algorithm>
#include <array>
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

// The kinds of a manifest's sections in the order a save writes them, which the rows of
// its box keep, and the role each names itself in: a node's and a view's as their boxes
// are, and a connection's as its curve is.
struct SectionKind {
  std::string_view word;
  std::uint32_t role;
};
constexpr auto section_kinds = std::to_array<SectionKind>(
    {{"manifest", VP_VIEW::role("muted")},
     {"view", VP_VIEW::role("view")},
     {"node", VP_VIEW::role("node")},
     {"connection", layer_roles[static_cast<std::size_t>(VP_VIEW::Layer::flow)]}});

constexpr std::size_t row_indent = 2; // columns a row is set in under the one it is of
constexpr std::size_t value_gap = 2;  // columns between the longest word and the values
// The words of a node's section that count how often its shader runs, each with what it
// counts, what gets a number of its own for it, the built-in a shader reads that number
// from, and what a change of it alters, as the tip of its curve says them.
struct CountWord {
  std::string_view word;
  std::string_view counts;
  std::string_view each;
  std::string_view builtin;
  std::string_view alters;
};
constexpr auto count_words = std::to_array<CountWord>(
    {{.word = "invocations",
      .counts = "the runs a frame",
      .each = "run",
      .builtin = "gl_GlobalInvocationID.x",
      .alters = "how often main runs, and how long the buffers its node writes are"},
     {.word = "vertex_count",
      .counts = "the runs an instance",
      .each = "run",
      .builtin = "gl_VertexIndex",
      .alters = "how many vertices an instance is drawn from"},
     {.word = "instance_count",
      .counts = "the instances a frame",
      .each = "instance",
      .builtin = "gl_InstanceIndex",
      .alters = "how many instances are drawn"}});

// A count as a relation of the runs layer says it, its word and its value, as invocations
// 1024: which of count_words, none for what is no count, and the value.
std::pair<const CountWord *, std::string_view> count_said(std::string_view said) {
  const std::size_t blank = std::min(said.find(' '), said.size());
  const auto word =
      std::ranges::find(count_words, said.substr(0, blank), &CountWord::word);
  return {word == count_words.end() ? nullptr : &*word, VP::trim(said.substr(blank))};
}

// The numbers the runs of a count get, each its own, the last one less than the count; of
// a count that is the length of the buffer at a port, to the last of that buffer.
std::string run_numbers(std::string_view count) {
  const std::optional<std::uint32_t> number = VP::number_in<std::uint32_t>(count);
  return number && *number != 0 ? std::format("0 to {}", *number - 1)
                                : std::format("0 to the last of {}", count);
}

// A word of a section as its box shows it: a param by its own name, in the role of the
// curve that hands it on, a word counting how often the node's shader runs in the role
// of the curve that says so, and any other word muted, as a node's box shows its recipe.
struct SectionWord {
  std::string key;
  std::string_view value;
  std::uint32_t role = VP_VIEW::role("muted");
  std::size_t line = 0;
};

// A section of a manifest, its kind by its place in section_kinds, and how many of the
// nodes above it in the file it shows under.
struct Section {
  std::size_t kind = 0;
  std::string_view name;
  std::string_view title; // its name, past the node it shows under
  std::size_t depth = 0;
  std::size_t line = 0;
  std::vector<SectionWord> words;
};

// A row of a manifest's box: what shows, and the line of the file it stands for, counted
// from 1; 0 for the blank row between two kinds of sections.
struct ManifestRow {
  CodeRow shown;
  std::size_t line = 0;
};

// The rows a view's manifest shows as, and where among them each section is, by its kind
// and its name, as node sim: its own name's row, and its words' after it.
struct ManifestRows {
  struct Place {
    std::string said;
    std::size_t first = 0;
    std::size_t count = 0;
  };
  std::vector<ManifestRow> rows;
  std::vector<Place> places;
};

// A line of a section: a param's and an image's name part from their value at the second
// =, any other word's at the first.
SectionWord word_of(std::string_view text, std::size_t line) {
  const auto halves = [](std::string_view whole) {
    const std::size_t equals = std::min(whole.find('='), whole.size());
    return std::pair(VP::trim(whole.substr(0, equals)),
                     VP::trim(whole.substr(std::min(equals + 1, whole.size()))));
  };
  const auto [word, value] = halves(text);
  const auto [name, given] = halves(value);
  if (word == "param")
    return {.key = std::string(name),
            .value = given,
            .role = layer_roles[static_cast<std::size_t>(VP_VIEW::Layer::engine)],
            .line = line};
  if (word == "image")
    return {.key = std::format("{} {}", word, name), .value = given, .line = line};
  return {.key = std::string(word),
          .value = value,
          .role =
              std::ranges::find(count_words, word, &CountWord::word) == count_words.end()
                  ? VP_VIEW::role("muted")
                  : layer_roles[static_cast<std::size_t>(VP_VIEW::Layer::runs)],
          .line = line};
}

// A manifest's sections, each kind's together, in the order the file has them; the
// comments, the blank lines and what stands before the first section left out. A node
// whose section follows that of a node it is inside, or of another inside that one, shows
// under it by the rest of its name, as that node's box lists it.
std::vector<Section> sections_in(std::string_view text) {
  std::vector<Section> sections;
  std::vector<std::string_view> inside; // the nodes the last one is inside, then itself
  bool known = false; // whether the section read is of a kind above, as no other loads
  std::size_t line = 0;
  for (const std::string_view row : VP::rows_in(text)) {
    ++line;
    const std::string_view said = VP::trim(row.substr(0, row.find('#')));
    if (!said.starts_with('[')) {
      if (known && !said.empty())
        sections.back().words.push_back(word_of(said, line));
      continue;
    }
    const std::string_view header = VP::trim(said.substr(1, said.find(']') - 1));
    const std::size_t space = std::min(header.find_first_of(VP::blanks), header.size());
    const auto kind =
        std::ranges::find(section_kinds, header.substr(0, space), &SectionKind::word);
    known = kind != section_kinds.end();
    if (!known)
      continue;
    const std::string_view name = VP::unquoted(VP::trim(header.substr(space)));
    Section section{.kind = static_cast<std::size_t>(kind - section_kinds.begin()),
                    .name = name,
                    .title = name,
                    .line = line};
    if (kind->word == "node") {
      while (!inside.empty() && !VP::within(name, inside.back()))
        inside.pop_back();
      if (!inside.empty() && name.size() > inside.back().size())
        section.title.remove_prefix(inside.back().size() + 1);
      section.depth = inside.size();
      inside.push_back(name);
    }
    sections.push_back(std::move(section));
  }
  std::ranges::stable_sort(sections, {}, &Section::kind);
  return sections;
}

// The columns a section's words are set in: under its name, but for the manifest's own,
// which has none.
std::size_t words_indent(const Section &section) {
  return section.name.empty() ? 0 : (section.depth + 1) * row_indent;
}

// A section's rows: its kind and its name, as another box names a node inside it, and
// under it its words, their values from a column on. A word given again right after
// itself, as a connection's to, is named once.
void add_section(ManifestRows &shown, const Section &section, std::size_t column) {
  const SectionKind &kind = section_kinds[section.kind];
  if (!section.name.empty()) {
    shown.places.push_back({.said = std::format("{} {}", kind.word, section.name),
                            .first = shown.rows.size(),
                            .count = section.words.size() + 1});
    shown.rows.push_back({.shown = {.text = std::format("{:{}}{} {}",
                                                        "",
                                                        section.depth * row_indent,
                                                        kind.word,
                                                        section.title),
                                    .runs = {{0, kind.role}}},
                          .line = section.line});
  }
  const std::size_t indent = words_indent(section);
  std::string_view last;
  for (const SectionWord &word : section.words) {
    const std::string_view key = word.key == last ? std::string_view() : word.key;
    shown.rows.push_back(
        {.shown = {.text = std::format(
                       "{:{}}{:<{}}{}", "", indent, key, column - indent, word.value),
                   .runs = {{0, word.role}, {column, VP_VIEW::role("text")}}},
         .line = word.line});
    last = word.key;
  }
}

// A view's manifest as the rows its box lists, a blank one between two kinds of
// sections, the values of a kind's words all in one column.
ManifestRows manifest_rows(std::string_view text) {
  const std::vector<Section> sections = sections_in(text);
  std::array<std::size_t, section_kinds.size()> columns{};
  for (const Section &section : sections)
    for (const SectionWord &word : section.words)
      columns[section.kind] = std::max(
          columns[section.kind], words_indent(section) + word.key.size() + value_gap);
  ManifestRows shown;
  std::size_t kind = 0;
  for (const Section &section : sections) {
    if (std::exchange(kind, section.kind) != section.kind && !shown.rows.empty())
      shown.rows.emplace_back();
    add_section(shown, section, columns[section.kind]);
  }
  return shown;
}

} // namespace
