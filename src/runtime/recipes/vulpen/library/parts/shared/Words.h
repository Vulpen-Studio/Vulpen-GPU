#pragma once

#include "runtime/Text.h"
#include "runtime/View.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "And there was given him dominion, and glory, and a kingdom, that all people, nations,
// and languages, should serve him: his dominion is an everlasting dominion, which shall
// not pass away, and his kingdom that which shall not be destroyed." Daniel 7:14

// The rows of a text, without their line breaks, the last after the last break.
inline std::vector<std::string> rows_of_text(std::string_view text) {
  std::vector<std::string> rows;
  for (std::size_t at = 0; at <= text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    rows.emplace_back(text.substr(at, end - at));
    at = end + 1;
  }
  return rows;
}

// UTF-8 (RFC 3629): each byte of a character past ASCII is at least this, and a byte
// that only continues a character starts with the bits 10.
constexpr unsigned char past_ascii = 0x80;
constexpr unsigned char continuation_mask = 0xC0;
constexpr unsigned char continuation = 0x80;

inline bool continues(char byte) {
  return (static_cast<unsigned char>(byte) & continuation_mask) == continuation;
}

// The start of the character a place is in, stepping back off the bytes that only
// continue one, so an edit or a move never cuts a UTF-8 character in two (F-271); the
// end for a place past it.
inline std::size_t character_start(std::string_view text, std::size_t place) {
  place = std::min(place, text.size());
  while (place > 0 && place < text.size() && continues(text[place]))
    --place;
  return place;
}

// The place past the character at a place; the end for a place at or past it.
inline std::size_t character_end(std::string_view text, std::size_t place) {
  if (place >= text.size())
    return text.size();
  ++place;
  while (place < text.size() && continues(text[place]))
    ++place;
  return place;
}

// Where a row of text from a byte on ends that shows no more than its room, as the editor
// and the terminal wrap their rows alike: after the last blank in it or just past it, so
// a word that fills the row keeps it and the blank after it ends the row unseen; cut
// where no blank is, as in a word longer than a row, at a character's start, so no piece
// of a row starts inside a character, nor a caret put at a piece's start, as home puts
// it.
inline std::size_t wrap_end(std::string_view text, std::size_t from, std::size_t room) {
  const std::size_t blank = text.substr(from, room + 1).find_last_of(' ');
  if (blank != std::string_view::npos && blank != 0)
    return from + blank + 1;
  std::size_t cut = std::min(from + room, text.size());
  while (cut > from + 1 && cut < text.size() && continues(text[cut]))
    --cut;
  while (cut < text.size() && continues(text[cut]))
    ++cut; // a room narrower than the character: the whole character, past the room
  return cut;
}

// The kinds of byte a run holds one of.
enum class Run : unsigned char { word, blank, other };

inline Run run_of(char byte) {
  const auto code = static_cast<unsigned char>(byte);
  if (code == ' ' || code == '\t')
    return Run::blank;
  const bool letter = (code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z');
  const bool digit = code >= '0' && code <= '9';
  return letter || digit || code == '_' || code >= past_ascii ? Run::word : Run::other;
}

inline bool is_digit(char byte) {
  return byte >= '0' && byte <= '9';
}

// How much of a text's start is a decimal number: its digits, a point with digits after
// it, an exponent, and the letters that end it, as the f of 0.5f; 0 for none.
inline std::size_t number_length(std::string_view text) {
  std::size_t at = 0;
  const auto digits = [&] {
    const std::size_t from = at;
    while (at < text.size() && is_digit(text[at]))
      ++at;
    return at > from;
  };
  const bool whole = digits();
  const std::size_t point = at;
  if (at < text.size() && text[at] == '.' && (++at, !digits()))
    at = point;
  if (!whole && at == point)
    return 0;
  const std::size_t mantissa = at;
  if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
    ++at;
    if (at < text.size() && (text[at] == '+' || text[at] == '-'))
      ++at;
    if (!digits())
      at = mantissa;
  }
  while (at < text.size() && run_of(text[at]) == Run::word)
    ++at;
  return at;
}

// The number a byte of a row is in, with its point and its exponent, as 0.65 or 1.5e-3f,
// and not its sign, which may be an operator; none where what stands there without a gap
// is no one number, as the version 1.2.3 or the name x.0.
inline std::optional<std::pair<std::size_t, std::size_t>> number_at(std::string_view row,
                                                                    std::size_t column) {
  const auto inside = [&](std::size_t at) {
    if (row[at] == '.' || run_of(row[at]) == Run::word)
      return true;
    return (row[at] == '+' || row[at] == '-') && at > 0 && at + 1 < row.size() &&
           (row[at - 1] == 'e' || row[at - 1] == 'E') && is_digit(row[at + 1]);
  };
  std::size_t from = column;
  std::size_t to = column;
  while (from > 0 && inside(from - 1))
    --from;
  while (to < row.size() && inside(to))
    ++to;
  const std::size_t length = number_length(row.substr(from, to - from));
  // The points after it end a sentence.
  if (column >= from + length ||
      row.substr(from + length, to - from - length).find_first_not_of('.') !=
          std::string_view::npos)
    return std::nullopt;
  return std::pair{from, from + length};
}

// What a double click selects in a row, so the editor and the terminal select alike
// (RV09): the number around the byte pressed, as number_at finds it, else the run around
// it of one kind, letters, digits and _, blanks, or any other byte, so a press on a name
// takes the name and one on an operator the operator. A byte past ASCII counts as a
// letter, so a run never splits a character. Past the row's end, the run that ends it;
// none in an empty row.
inline std::pair<std::size_t, std::size_t> word_at(std::string_view row,
                                                   std::size_t column) {
  if (row.empty())
    return {0, 0};
  column = std::min(column, row.size() - 1);
  if (const auto number = number_at(row, column))
    return *number;
  const Run pressed = run_of(row[column]);
  std::size_t from = column;
  std::size_t to = column + 1;
  while (from > 0 && run_of(row[from - 1]) == pressed)
    --from;
  while (to < row.size() && run_of(row[to]) == pressed)
    ++to;
  return {from, to};
}

// Where control with backspace deletes back to from a column, so the editor and the
// terminal delete alike (RV09): past the blanks before it, then the other bytes, then the
// word before them, so a path, a dotted name or a link goes a part at a time, a folder
// with its slash, and blanks with the word before them.
inline std::size_t word_before(std::string_view row, std::size_t column) {
  column = std::min(column, row.size());
  for (const Run run : {Run::blank, Run::other, Run::word})
    while (column > 0 && run_of(row[column - 1]) == run)
      --column;
  return column;
}

// Where control with delete deletes on to from a column, as word_before goes back, the
// other way: past the blanks after it, then the other bytes, then the word after them.
inline std::size_t word_after(std::string_view row, std::size_t column) {
  column = std::min(column, row.size());
  for (const Run run : {Run::blank, Run::other, Run::word})
    while (column < row.size() && run_of(row[column]) == run)
      ++column;
  return column;
}

// The C++ class a name gives: command-line gives CommandLine, as a file new starts names
// its class by its stem, so the parts that name one name it alike (RV09).
inline std::string class_of(std::string_view name) {
  std::string type;
  bool upper = true;
  for (const char letter : name) {
    if (letter == '-') {
      upper = true;
      continue;
    }
    type.push_back(upper && letter >= 'a' && letter <= 'z'
                       ? static_cast<char>(letter - 'a' + 'A')
                       : letter);
    upper = false;
  }
  return type;
}

// The stem a copy's name is numbered from and the first number after it: the name's
// trailing digits counted on, as a copy of wave2 is wave3, else 2, as one of wave is
// wave2.
inline std::pair<std::string_view, std::size_t> numbered(std::string_view name) {
  const std::size_t stem = name.find_last_not_of("0123456789") + 1;
  std::size_t number = 0;
  if (stem == 0 || stem == name.size() ||
      std::from_chars(name.data() + stem, name.data() + name.size(), number).ec !=
          std::errc{})
    return {name, 2};
  return {name.substr(0, stem), number + 1};
}

// The files a folder holding these lacks to draw, the stages VP::missing_stages names,
// each named as the first of its draw stages, as Name.frag beside a lone Name.vert: what
// a node's menu offers new to make, and new with no path makes first, so both name them
// as the warning of a node lacking them does (RV09). Never what only adds to a draw, as a
// .geom, nor C++ or a .comp: a path typed names those.
inline std::vector<std::string> lacking(const std::vector<std::string> &files) {
  std::vector<std::string> words;
  const auto first = std::ranges::find_if(files, [](const std::string &file) {
    return std::ranges::any_of(VP::stages, [&](std::string_view stage) {
      return stage != VP::compute_stage && file.ends_with(stage);
    });
  });
  if (first == files.end())
    return words;
  const std::string stem = first->substr(0, first->rfind('.'));
  for (const std::string_view stage : VP::missing_stages(files))
    words.push_back(stem + std::string(stage));
  return words;
}

// Whether a line names the view it addresses by its first word, as `<name>: …` or `: …`,
// or holds no word: a part that sends lines as typed, as the terminal and the agent do,
// sends such a line as it is, and any other to the view lines go to (RV09).
inline bool addressed(std::string_view line) {
  const std::vector<std::string_view> words = VP::words_in(line);
  return words.empty() || words.front().ends_with(':');
}

// Whether a word of node add or node set holds a param's value: none with a blank, which
// parts the words, so set_line sets that one.
inline bool one_word(std::string_view value) {
  return value.find_first_of(VP::blanks) == std::string_view::npos;
}

// The line setting a param of a node, its value in quotes where it holds a blank or has
// quotes of its own, as param set takes one pair off (F-387): a param of a node inside
// the recipe the node uses, as relations.folder, is set on that node.
inline std::string
set_line(std::string_view node, std::string_view key, std::string_view value) {
  const std::size_t dot = key.rfind('.');
  const std::string inside = dot == std::string_view::npos
                                 ? std::string()
                                 : std::format(".{}", key.substr(0, dot));
  return std::format("param set {}{} {} {}",
                     node,
                     inside,
                     key.substr(dot + 1), // past none, the whole key
                     one_word(value) && VP::unquoted(value) == value
                         ? std::string(value)
                         : std::format("\"{}\"", value));
}

// The command a terminal in a window runs a line by as typed, so the line shows there
// with what it answers, and undo takes it back as one step (V06).
constexpr std::string_view type_command = "type";

// The line a key's chord, a press or a menu's line goes by: through a terminal's type,
// while one registers it; else the line itself, addressed to the current view as a
// terminal addresses one typed, which the part sends as typed and logs the answer of,
// as no row shows it (RV10). The port is asked which view is current only then. One
// rule for every part that hands a line on (C02).
template <class Commands>
std::string typed_line(std::string_view line, bool terminal, Commands &commands) {
  if (terminal)
    return std::string(type_command).append(" ").append(line);
  const std::string_view current = commands.current();
  return current.empty() || addressed(line)
             ? std::string(line)
             : std::string(current).append(": ").append(line);
}

} // namespace
