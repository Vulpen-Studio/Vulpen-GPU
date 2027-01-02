#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

// The small helpers the engine's files share, each written once (C02, C06): what
// manifests, kept files and lines are read with, what an error lists names with, and the
// one found in a range. At the bottom of the include map, it includes nothing of ours.
namespace VP {

// "And he was clothed with a vesture dipped in blood: and his name is called The Word of
// God." Revelation 19:13

// What parts the words of a line, the \r a Windows file ends each line with too.
inline constexpr std::string_view blanks = " \t\r";
// What holds a word's blanks in it, as a path's: "C:/Users/First Last/p".
inline constexpr char word_quote = '"';

// The text without the blanks it starts and ends with.
inline std::string_view trim(std::string_view text) {
  const std::size_t first = text.find_first_not_of(blanks);
  if (first == std::string_view::npos)
    return {};
  return text.substr(first, text.find_last_not_of(blanks) - first + 1);
}

// A view as a message names it: by its name, the view vulpen started with by its empty
// one, as a line addresses that view with : alone.
inline std::string_view view_said(std::string_view view) {
  return view.empty() ? std::string_view("the view vulpen started with") : view;
}

// A line's words, as the blanks part them; none for a blank line. The command port reads
// a line and a usage by them, and the parts the lines they keep, guard and hand on, so a
// tab parts words alike everywhere. A word in quotes is one with its blanks, as a path
// holding one: from a quote that starts a word to the next a blank or the line's end
// follows, the quotes kept, as a part handing the line on keeps them, and unquoted takes
// them off where a word names a path (F-237) or is a param's value (F-388). A quote
// anywhere else is a letter as any, and nothing escapes, so a Windows path's \ stays as
// typed.
inline std::vector<std::string_view> words_in(std::string_view line) {
  std::vector<std::string_view> words;
  for (std::size_t at = line.find_first_not_of(blanks); at != std::string_view::npos;) {
    std::size_t end = std::min(line.find_first_of(blanks, at), line.size());
    if (line[at] == word_quote)
      for (std::size_t close = line.find(word_quote, at + 1);
           close != std::string_view::npos;
           close = line.find(word_quote, close + 1))
        if (close + 1 == line.size() ||
            blanks.find(line[close + 1]) != std::string_view::npos) {
          end = close + 1;
          break;
        }
    words.push_back(line.substr(at, end - at));
    at = line.find_first_not_of(blanks, end);
  }
  return words;
}

// A type's name after its article, as an error says what a value is none of: an int, an
// Image, and a uint, as it is read aloud.
inline std::string with_article(std::string_view name) {
  return std::string(name.find_first_of("aeioAEIO") == 0 ? "an " : "a ").append(name);
}

// A word without the quotes around it, as a path in quotes holds them; any other as it
// is.
inline std::string_view unquoted(std::string_view word) {
  return word.size() >= 2 && word.front() == word_quote && word.back() == word_quote
             ? word.substr(1, word.size() - 2)
             : word;
}

// A word as a line holds it: in quotes where it holds a blank, so words_in reads it as
// one again, as a path a part sends or the log keeps; one in quotes already as it is.
inline std::string quoted(std::string_view word) {
  if (word.find_first_of(blanks) == std::string_view::npos ||
      (word.size() >= 2 && word.front() == word_quote && word.back() == word_quote))
    return std::string(word);
  return std::string(1, word_quote).append(word).append(1, word_quote);
}

// The whole text as a number of the type; none where it holds anything more, a number
// the type cannot hold, or nan or inf, which no two GPUs need clamp or compare alike
// (GLSL02).
template <class T> std::optional<T> number_in(std::string_view text) {
  T value{};
  const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size())
    return std::nullopt;
  if constexpr (std::is_floating_point_v<T>) {
    if (!std::isfinite(value))
      return std::nullopt;
  }
  return value;
}

// Names one after another, as an error lists them, or words as the log keeps them; an
// empty one too, as a blank line is one of a text's lines.
template <class Names>
std::string joined(const Names &names, std::string_view between = ", ") {
  std::string text;
  bool first = true;
  for (const auto &name : names) // a view of names may make each as it is read
    text.append(std::exchange(first, false) ? "" : between).append(name);
  return text;
}

// The one of a range whose member is the value, as a pointer that lasts as long as the
// range does; none where it holds none. One call for the find, its test against the end
// and the address, which a function looking one up by its name wrote out each time.
template <class Range, class Value, class Member>
auto found_in(Range &range, const Value &value, Member member) {
  const auto found = std::ranges::find(range, value, member);
  return found == std::ranges::end(range) ? nullptr : &*found;
}

// The first of a range the test fits, likewise.
template <class Range, class Fits> auto found_in(Range &range, Fits fits) {
  const auto found = std::ranges::find_if(range, fits);
  return found == std::ranges::end(range) ? nullptr : &*found;
}

// A text's rows, the empty ones too, so counting them numbers each as an editor does,
// without the \r a Windows file ends each with, as views into the text; none past the
// last line break.
inline std::vector<std::string_view> rows_in(std::string_view text) {
  std::vector<std::string_view> rows;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::size_t stop = end > at && text[end - 1] == '\r' ? end - 1 : end;
    rows.push_back(text.substr(at, stop - at));
    at = end + 1;
  }
  return rows;
}

// Those of them that hold anything.
inline std::vector<std::string_view> lines_in(std::string_view text) {
  std::vector<std::string_view> lines = rows_in(text);
  std::erase(lines, std::string_view());
  return lines;
}

} // namespace VP
