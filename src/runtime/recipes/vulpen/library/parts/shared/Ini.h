#pragma once

#include "runtime/Operator.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Verily, verily, I say unto you, If a man keep my saying, he shall never see death."
// John 8:51

// A row of an .ini that holds more than blanks and a comment: its line, counted from 1,
// as a mistake names it, and its text, the comment cut and the blanks trimmed.
struct Row {
  std::size_t line = 0;
  std::string_view text;
};

// How every part's .ini reads, the palette's theme, the keys' keymap and the files the
// font and the graph keep, so one rule holds for all of them (RV09): a row a line, a # at
// its start or after a blank and what follows a comment, so a word may hold one, as the
// keymap's control+#, and a row of nothing more left out. The part hands it the text it
// read, and says itself what a row means.
inline std::vector<Row> rows_of(std::string_view text) {
  std::vector<Row> rows;
  std::size_t line = 0;
  for (const std::string_view whole : VP::rows_in(text)) {
    ++line;
    std::size_t comment = whole.find('#');
    while (comment != std::string_view::npos && comment != 0 &&
           VP::blanks.find(whole[comment - 1]) == std::string_view::npos)
      comment = whole.find('#', comment + 1);
    const std::string_view row = VP::trim(whole.substr(0, comment));
    if (!row.empty())
      rows.push_back({line, row});
  }
  return rows;
}

// A row's key and its value, trimmed, either side of its first =; none without one.
inline std::optional<std::pair<std::string_view, std::string_view>>
key_value(std::string_view row) {
  const std::size_t equals = row.find('=');
  if (equals == std::string_view::npos)
    return std::nullopt;
  return std::pair{VP::trim(row.substr(0, equals)), VP::trim(row.substr(equals + 1))};
}

// Whether a command registered now takes a line, as the terminal's type takes one a
// press hands on: its usage's words before the first placeholder start it.
inline bool registered(std::string_view line, std::span<const VP::Usage> usages) {
  return std::ranges::any_of(usages, [&](const VP::Usage &usage) {
    const std::string_view name =
        VP::trim(usage.usage.substr(0, usage.usage.find_first_of("<[")));
    return line.starts_with(name) &&
           (line.size() == name.size() || line[name.size()] == ' ');
  });
}

// The numbers a value holds, between blanks; none when a word is no number, or one no
// .ini means, nan or an infinity, which a caller would round or draw.
inline std::vector<float> numbers_of(std::string_view text) {
  std::vector<float> numbers;
  for (text = VP::trim(text); !text.empty(); text = VP::trim(text)) {
    const std::size_t length = std::min(text.find_first_of(VP::blanks), text.size());
    const std::optional<float> number = VP::number_in<float>(text.substr(0, length));
    if (!number)
      return {};
    numbers.push_back(*number);
    text.remove_prefix(length);
  }
  return numbers;
}

} // namespace
