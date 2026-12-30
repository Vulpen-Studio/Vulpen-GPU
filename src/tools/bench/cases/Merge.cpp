#include "shared/Merge.h"

#include "tools/bench/Bench.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The library's shared/Merge.h: what another program wrote of a file comes into the text
// a person types meanwhile, by rows, so neither's work goes unseen. A text of a check is
// a word, each letter a row. A row lost here is a person's or an agent's work gone with
// nothing said, so texts made at random hold to it too.

namespace VP::bench {

namespace {

std::vector<std::string> rows_of(std::string_view word) {
  std::vector<std::string> rows;
  for (const char letter : word)
    rows.emplace_back(1, letter);
  return rows;
}

std::string word_of(std::span<const std::string> rows) {
  std::string word;
  for (const std::string &row : rows)
    word += row;
  return word;
}

std::string shown(std::span<const Hunk> hunks) {
  std::string text;
  for (const Hunk &hunk : hunks)
    text += std::format(" [{} {})", hunk.was, hunk.was_end);
  return text.empty() ? " none" : text;
}

::Edited typed_as(std::string_view was, std::string_view typed, std::size_t caret) {
  ::Edited text;
  text.lines = rows_of(typed);
  text.changed = was != typed;
  text.caret = text.anchor = {caret, 0};
  return text;
}

// The text once the file went from was to now, its caret's row before a |, then the
// file's rows both changed; and what undo leaves of it.
std::string taken(std::string_view was,
                  std::string_view typed,
                  std::string_view now,
                  std::size_t at) {
  ::Edited text = typed_as(was, typed, at);
  std::vector<Hunk> clashes;
  take_in(text, rows_of(was), rows_of(now), clashes);
  std::string word = word_of(text.lines);
  word.insert(text.caret.row, 1, '|');
  std::string told = std::format("{} typed {}, the file {}: {}{}, both{}",
                                 was,
                                 typed,
                                 now,
                                 word,
                                 text.changed ? " changed" : "",
                                 shown(clashes));
  if (text.undone.empty())
    return told + "; no edit";
  undo(text, false);
  const std::string back = word_of(text.lines);
  const bool changed = text.changed;
  undo(text, true);
  word.erase(word.find('|'), 1);
  return told +
         std::format("; undone {}{}{}",
                     back,
                     changed ? " changed" : "",
                     word_of(text.lines) == word ? "" : ", and made again another");
}

} // namespace

void cases(Bench &bench) {
  bench.check("Merge.h/take_in", [](Rows &rows) {
    struct Case {
      std::string_view was;
      std::string_view typed;
      std::string_view now;
      std::size_t caret = 0;
    };
    for (const Case &each : {Case{"abcdef", "abcdef", "abXdef", 4},
                             Case{"abcdef", "abcdef", "XYabcdef", 2},
                             Case{"abcdef", "abcdef", "def", 4},
                             Case{"abcdef", "abcdef", "def", 1},
                             Case{"abcdef", "aTcdef", "abcdXf", 1},
                             Case{"abcdef", "abcdTf", "aXYcdef", 4},
                             Case{"abcdef", "aTcdef", "abXdef", 1},
                             Case{"abcdef", "aTcdef", "aXcdef", 1},
                             Case{"abcdef", "aTcdef", "aTcdef", 1},
                             Case{"abcdef", "aTcdef", "aTcdXf", 1},
                             Case{"abcdef", "abTcdef", "abXcdef", 2},
                             Case{"abcdef", "abTcdef", "aXcdef", 2},
                             Case{"abcdef", "abTcdef", "abXdef", 2},
                             Case{"abcdef", "abTcdef", "aXdef", 2},
                             Case{"abcdef", "aTcdef", "acdef", 1},
                             Case{"abcdef", "acdef", "aXcdef", 1},
                             Case{"abcdef", "aTcdUf", "aXcdYf", 1},
                             Case{"abcdef", "abcdefT", "Xabcdef", 6},
                             Case{"abcdef", "abcdefT", "abcdefX", 6}})
      rows.row(taken(each.was, each.typed, each.now, each.caret));
  });
  bench.check("Merge.h/take_in, a file written twice", [](Rows &rows) {
    ::Edited text = typed_as("abcdef", "aTcdef", 1);
    std::vector<Hunk> clashes;
    take_in(text, rows_of("abcdef"), rows_of("aXcdef"), clashes);
    rows.row(std::format(
        "both changed a row: {}, both{}", word_of(text.lines), shown(clashes)));
    take_in(text, rows_of("aXcdef"), rows_of("PQaXcdef"), clashes);
    rows.row(std::format(
        "two rows more above it: {}, both{}", word_of(text.lines), shown(clashes)));
    const auto settled = [&](std::string_view typed) {
      std::vector<Hunk> left = clashes;
      const std::vector<std::string> file = rows_of("PQaXcdef");
      const std::vector<std::string> now = rows_of(typed);
      settle(left,
             differing(std::vector<std::string_view>(file.begin(), file.end()),
                       std::vector<std::string_view>(now.begin(), now.end())));
      rows.row(std::format("typed {}, both{}", typed, shown(left)));
    };
    for (const std::string_view typed : {"PQaTcdef", "PQaXcdef", "PQaXTcdef", "PQaXcdeT"})
      settled(typed);
  });
  // Any row both or either wrote stands in the text, or among the rows told as both's; a
  // row neither touched stands in it once; and undo gives back what was typed.
  bench.check("Merge.h/take_in, texts made at random", [](Rows &rows) {
    std::mt19937 dice(7);
    const auto changed = [&](std::string text, char first) {
      for (int step = 0; step < 3; ++step) {
        const std::size_t at = dice() % (text.size() + 1);
        if (dice() % 3 == 0 || at == text.size())
          text.insert(at, 1, static_cast<char>(first + step));
        else if (dice() % 2 == 0)
          text[at] = static_cast<char>(first + step);
        else
          text.erase(at, 1);
      }
      return text;
    };
    std::size_t lost = 0;
    std::size_t wrong = 0;
    std::size_t back = 0;
    std::size_t both = 0;
    constexpr std::size_t count = 20000;
    for (std::size_t round = 0; round < count; ++round) {
      const std::string was = "abcdefghij";
      const std::string typed = changed(was, 'A');
      const std::string now = changed(was, '0');
      ::Edited text = typed_as(was, typed, 0);
      std::vector<Hunk> clashes;
      take_in(text, rows_of(was), rows_of(now), clashes);
      const std::string word = word_of(text.lines);
      std::string shown_apart;
      for (const Hunk &clash : clashes)
        shown_apart += now.substr(clash.was, clash.was_end - clash.was);
      both += clashes.empty() ? 0 : 1;
      const auto holds = [](std::string_view in, char row) {
        return in.find(row) != std::string_view::npos;
      };
      for (const char row : typed)
        lost += !holds(was, row) && !holds(word, row) ? 1 : 0;
      for (const char row : now)
        lost += !holds(was, row) && !holds(word, row) && !holds(shown_apart, row) ? 1 : 0;
      for (const char row : was)
        if (clashes.empty())
          wrong += holds(word, row) != (holds(typed, row) && holds(now, row)) ||
                           std::ranges::count(word, row) > 1
                       ? 1
                       : 0;
      if (!text.undone.empty())
        undo(text, false);
      back += word_of(text.lines) != typed ? 1 : 0;
    }
    rows.row(std::format("{} pairs, {} with rows both changed: {} rows lost, {} neither "
                         "touched wrong, {} not back by undo",
                         count,
                         both > 0 && both < count ? "some" : "not some",
                         lost,
                         wrong,
                         back));
  });
  bench.check("Merge.h/told", [](Rows &rows) {
    const auto say = [&](std::string_view was, std::string_view now, std::size_t around) {
      const std::vector<std::string> from = rows_of(was);
      const std::vector<std::string> to = rows_of(now);
      const std::vector<std::string_view> before(from.begin(), from.end());
      const std::vector<std::string_view> after(to.begin(), to.end());
      rows.row(
          std::format("{} to {}, {} around: {}",
                      was,
                      now,
                      around,
                      escaped(told(before, after, differing(before, after), around))));
    };
    say("abcdef", "abXdef", 0);
    say("abcdef", "abXdef", 1);
    say("abcdef", "abXYcdef", 0);
    say("abcdef", "bcdef", 1);
    say("abcdef", "abcdefX", 3);
    say("", "X", 3);
  });
}

} // namespace VP::bench
