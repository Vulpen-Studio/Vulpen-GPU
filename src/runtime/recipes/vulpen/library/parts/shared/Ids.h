#pragma once

#include <cstddef>
#include <string_view>

// What an ID of the principles and requirements is, as RV00 or CPP12, and where a
// document defines one, for each part that reads them: the terminal, which links an ID,
// and relations, which draws what cites it, agree on which words are IDs (C02).
namespace {

// "He telleth the number of the stars; he calleth them all by their names." Psalm 147:4

// Its capitals, as V, RV or GLSL, then two digits, or three once a section outgrows two.
constexpr std::string_view id_capitals = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr std::size_t id_letters_most = 5;
constexpr std::size_t id_digits_least = 2;
constexpr std::size_t id_digits_most = 3;
// What opens a row that defines an ID, the ID first in its bold, as - **RV00** or
// - **V05 Features are recipes.**
constexpr std::string_view id_bullet = "- **";

inline bool id_capital(char byte) {
  return id_capitals.find(byte) != std::string_view::npos;
}

inline bool id_digit(char byte) {
  return byte >= '0' && byte <= '9';
}

// The length of the ID that starts at a byte of the text and ends a word there; 0 for
// none, as past the text's end.
inline std::size_t id_length(std::string_view text, std::size_t at) {
  std::size_t end = at;
  while (end < text.size() && id_capital(text[end]))
    ++end;
  const std::size_t letters = end - at;
  while (end < text.size() && id_digit(text[end]))
    ++end;
  const std::size_t digits = end - at - letters;
  const bool ends =
      end >= text.size() || !(id_capital(text[end]) || id_digit(text[end]) ||
                              (text[end] >= 'a' && text[end] <= 'z'));
  return letters > 0 && letters <= id_letters_most && digits >= id_digits_least &&
                 digits <= id_digits_most && ends
             ? end - at
             : 0;
}

// Whether a word is an ID, whole.
inline bool id_like(std::string_view word) {
  return !word.empty() && id_length(word, 0) == word.size();
}

// The ID a row defines, its blanks before the bullet passed over; empty for none.
inline std::string_view defined_id(std::string_view row) {
  const std::size_t first = row.find_first_not_of(" \t");
  if (first == std::string_view::npos || !row.substr(first).starts_with(id_bullet))
    return {};
  const std::size_t at = first + id_bullet.size();
  return row.substr(at, id_length(row, at));
}

} // namespace
