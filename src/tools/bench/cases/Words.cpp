#include "shared/Words.h"

#include "tools/bench/Bench.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The library's shared/Words.h: how the editor and the terminal take a text's rows and
// its words, so both select and delete alike, and how parts name a class, a copy and the
// shader files a folder lacks.

namespace VP::bench {

template <> struct Shown<::Run> {
  static std::string text(::Run run, Names &) {
    return run == ::Run::word ? "word" : run == ::Run::blank ? "blank" : "other";
  }
};

namespace {

std::string joined_rows(const std::vector<std::string> &rows) {
  std::string text;
  for (const std::string &row : rows)
    text.append(&row == rows.data() ? "" : "\n").append(row);
  return text;
}

} // namespace

void cases(Bench &bench) {
  bench.sweep("Words.h/rows_of_text", rows_of_text, domain::FileText{});
  bench.holds(
      "Words.h/rows_of_text",
      "joined by line breaks, its rows are the text",
      [](std::string_view text) { return joined_rows(rows_of_text(text)) == text; },
      domain::FileText{});

  bench.sweep("Words.h/run_of", run_of);

  bench.sweep("Words.h/character_start", character_start);
  bench.holds("Words.h/character_start",
              "at the place or before it, never past the text, and on no byte that only "
              "continues a character, but at the text's start",
              [](std::string_view text, std::size_t place) {
                const std::size_t start = character_start(text, place);
                return start <= std::min(place, text.size()) &&
                       (start == 0 || start == text.size() || !continues(text[start]));
              });
  bench.sweep("Words.h/character_end", character_end);
  bench.holds("Words.h/character_end",
              "past the place, never past the text, and on no byte that only continues "
              "a character",
              [](std::string_view text, std::size_t place) {
                const std::size_t end = character_end(text, place);
                return end <= text.size() && (end > place || end == text.size()) &&
                       (end == text.size() || !continues(text[end]));
              });

  bench.sweep("Words.h/word_at", word_at);
  bench.holds("Words.h/word_at",
              "the number the byte pressed, or the last, is in, or the run holding it, "
              "only bytes of its kind, that ends where the kind does",
              [](std::string_view row, std::size_t column) {
                const auto [from, to] = word_at(row, column);
                if (row.empty())
                  return from == 0 && to == 0;
                const std::size_t pressed = std::min(column, row.size() - 1);
                if (const auto number = number_at(row, pressed))
                  return number->first == from && number->second == to;
                const ::Run run = run_of(row[pressed]);
                return from <= pressed && pressed < to && to <= row.size() &&
                       std::all_of(row.begin() + static_cast<std::ptrdiff_t>(from),
                                   row.begin() + static_cast<std::ptrdiff_t>(to),
                                   [&](char byte) { return run_of(byte) == run; }) &&
                       (from == 0 || run_of(row[from - 1]) != run) &&
                       (to == row.size() || run_of(row[to]) != run);
              });

  bench.sweep("Words.h/number_length", number_length);
  bench.sweep("Words.h/number_at", number_at);
  bench.holds("Words.h/number_at",
              "holds the byte asked for, starts at a digit or a point, and no letter, "
              "digit or number goes on before it",
              [](std::string_view row, std::size_t column) {
                if (column >= row.size())
                  return true;
                const auto number = number_at(row, column);
                if (!number)
                  return true;
                const auto [from, to] = *number;
                return from <= column && column < to && to <= row.size() &&
                       (is_digit(row[from]) || row[from] == '.') &&
                       (from == 0 ||
                        (row[from - 1] != '.' && run_of(row[from - 1]) != ::Run::word));
              });
  // Rows a person double clicks in: what is selected from each byte, between | where it
  // changes.
  bench.check("Words.h/word_at", [](Rows &rows) {
    for (const std::string_view row : {"0.65",
                                       "-0.65,1.",
                                       "x = 1.5e-3f;",
                                       "2e+10",
                                       ".5f + a.5",
                                       "1.2.3",
                                       "0x1e-3",
                                       "the-3",
                                       "vec3(0.5).xy",
                                       "in 2026.",
                                       "wave.speed2",
                                       "1..2",
                                       "3D 1e 1e-"}) {
      std::string took;
      std::pair<std::size_t, std::size_t> last{row.size(), row.size()};
      for (std::size_t at = 0; at < row.size(); ++at)
        if (const auto word = word_at(row, at); word != last) {
          took.append(took.empty() ? "" : "|")
              .append(row.substr(word.first, word.second - word.first));
          last = word;
        }
      rows.row(std::format("{} -> {}", row, took));
    }
  });

  bench.sweep("Words.h/word_before", word_before);
  bench.holds("Words.h/word_before",
              "back from the column, and the bytes passed are blanks, then others, then "
              "a word",
              [](std::string_view row, std::size_t column) {
                const std::size_t end = std::min(column, row.size());
                const std::size_t start = word_before(row, column);
                const auto stage = [](::Run run) {
                  return run == ::Run::blank ? 0 : run == ::Run::other ? 1 : 2;
                };
                int reached = 0;
                for (std::size_t at = end; at > start; --at) {
                  const int now = stage(run_of(row[at - 1]));
                  if (now < reached)
                    return false;
                  reached = now;
                }
                return start <= end;
              });
  bench.sweep("Words.h/word_after", word_after);
  bench.holds("Words.h/word_after",
              "on from the column, never past the row's end",
              [](std::string_view row, std::size_t column) {
                const std::size_t end = word_after(row, column);
                return end >= std::min(column, row.size()) && end <= row.size();
              });
  bench.holds("Words.h/word_after",
              "as word_before on the row reversed",
              [](std::string_view row, std::size_t column) {
                const std::string reversed(row.rbegin(), row.rend());
                const std::size_t at = std::min(column, row.size());
                return row.size() - word_after(row, at) ==
                       word_before(reversed, row.size() - at);
              });

  bench.sweep("Words.h/class_of", class_of, domain::Name{});
  bench.holds(
      "Words.h/class_of",
      "the name without its dashes, each letter after one upper case",
      [](std::string_view name) {
        std::string undashed;
        std::ranges::copy_if(name, std::back_inserter(undashed), [](char letter) {
          return letter != '-';
        });
        const std::string type = class_of(name);
        return type.size() == undashed.size() &&
               std::ranges::equal(type, undashed, [](char made, char given) {
                 return made == given || (given >= 'a' && given <= 'z' &&
                                          made == static_cast<char>(given - 'a' + 'A'));
               });
      },
      domain::Name{});

  bench.sweep("Words.h/numbered", numbered, domain::Name{});
  bench.check("Words.h/numbered", [](Rows &rows) {
    for (const std::string_view name : {"wave",
                                        "wave2",
                                        "wave9",
                                        "wave10",
                                        "wave0",
                                        "wave01",
                                        "2",
                                        "",
                                        "w2a",
                                        "wave18446744073709551615",
                                        "wave18446744073709551616"}) {
      const auto [stem, number] = numbered(name);
      rows.row(std::format("a copy of {} -> {}{}", escaped(name), stem, number));
    }
  });
  bench.holds(
      "Words.h/numbered",
      "the copy's name is not the name",
      [](std::string_view name) {
        const auto [stem, number] = numbered(name);
        return std::format("{}{}", stem, number) != name;
      },
      domain::Name{});

  bench.sweep("Words.h/addressed", addressed);
  // The lines the terminal and the agent send as they are, which no sweep's text names: a
  // first word that ends in :, as <name>: and :, wherever it starts. Any other line goes
  // to the view lines go to, a : later in it too.
  bench.check("Words.h/addressed", [](Rows &rows) {
    for (const std::string_view sent : {"wave: info",
                                        ": view list",
                                        "  wave: info",
                                        "wave:",
                                        ":",
                                        "info wave:",
                                        "wave :info",
                                        "a:b c",
                                        "info"})
      rows.row(std::format("{} -> {}", escaped(sent), addressed(sent)));
  });

  bench.sweep("Words.h/one_word", one_word);
  bench.sweep(
      "Words.h/set_line", set_line, domain::NodePath{}, domain::Name{}, domain::Word{});
  bench.holds("Words.h/set_line",
              "it ends in the value, in a pair of quotes where that holds a blank or has "
              "quotes of its own",
              [](std::string_view node, std::string_view key, std::string_view value) {
                const std::string line = set_line(node, key, value);
                return one_word(value) && unquoted(value) == value
                           ? line.ends_with(value)
                           : line.ends_with(std::format(" \"{}\"", value));
              });
  bench.check("Words.h/set_line", [](Rows &rows) {
    for (const auto &[key, value] :
         std::vector<std::pair<std::string_view, std::string_view>>{
             {"speed", "2"},
             {"file", "/a b/c.png"},
             {"previews", "\"a b.x,c.y\""},
             {"relations.folder", "/a b"},
             {"one.two.three", "4"},
             {"quoted", "\"ab\""},
             {"empty", ""}})
      rows.row(set_line("ide.graph", key, value));
  });
  bench.sweep("Words.h/lacking", lacking);
  bench.check("Words.h/lacking", [](Rows &rows) {
    const std::vector<std::vector<std::string>> folders{{},
                                                        {"Name.vert"},
                                                        {"Name.frag"},
                                                        {"Name.vert", "Name.frag"},
                                                        {"Name.comp"},
                                                        {"Name.cpp", "Name.h"},
                                                        {"a.vert", "b.frag"},
                                                        {"Name.geom"},
                                                        {"Name.geom", "Name.vert"},
                                                        {"Name.cpp", "Name.vert"},
                                                        {".vert"},
                                                        {"a.b.vert"},
                                                        {"vert"},
                                                        {"Name.tesc"},
                                                        {"Name.comp", "Name.vert"}};
    for (const std::vector<std::string> &files : folders)
      rows.row(std::format(
          "{} lacks {}", show(files, rows.names()), show(lacking(files), rows.names())));
  });

  bench.sweep("Words.h/wrap_end", wrap_end);
  // A row cut where no blank is, its room ending inside a letter of two or three bytes
  // after the row's first, which the sweep's texts never reach: the cut steps back to the
  // letter's start, so no piece of a row starts inside a character. Only a letter wider
  // than the whole room passes it.
  bench.check("Words.h/wrap_end", [](Rows &rows) {
    for (const auto &[text, from, room] :
         std::vector<std::tuple<std::string_view, std::size_t, std::size_t>>{
             {"a\xC3\xA9", 0, 2},
             {"a\xE2\x82\xAC", 0, 2},
             {"a\xE2\x82\xAC", 0, 3},
             {"\xC3\xA9\xC3\xA9", 0, 3},
             {"ab\xC3\xA9", 1, 2},
             {"a\xC3\xA9", 0, 1},
             {"\xE2\x82\xAC", 0, 1}})
      rows.row(std::format("{} from {}, room {} -> {}",
                           escaped(text),
                           from,
                           room,
                           wrap_end(text, from, room)));
  });
  bench.holds(
      "Words.h/wrap_end",
      "a row wrapped from a character on ends past it, within the text; cut where "
      "no blank is, at a character's start, within its room but for a character "
      "wider than it",
      [](std::string_view text, std::size_t from, std::size_t room) {
        if (room == 0 || from >= text.size() || text.size() - from <= room ||
            continues(text[from]))
          return true; // as rows are wrapped: from a character on, past the room
        const std::size_t end = wrap_end(text, from, room);
        if (end <= from || end > text.size())
          return false;
        const std::size_t blank = text.substr(from, room + 1).find_last_of(' ');
        if (blank != std::string_view::npos && blank != 0)
          return true;
        std::size_t first = from + 1;
        while (first < text.size() && continues(text[first]))
          ++first;
        return (end == text.size() || !continues(text[end])) &&
               (end - from <= room || end == first);
      });
}

} // namespace VP::bench
