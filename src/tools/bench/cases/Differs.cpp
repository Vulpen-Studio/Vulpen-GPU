#include "shared/Differs.h"

#include "tools/bench/Bench.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's shared/Differs.h: which rows of a text differ from another's, and what a
// margin says of each. A text of a check is a word, each letter a row. A sign a row off
// tells a person a wrong row, and nothing says so, so each end of a text has its row
// here, and texts made at random hold to what a diff promises.

namespace VP::bench {

namespace {

std::vector<std::string_view> rows_of(std::string_view word) {
  std::vector<std::string_view> rows;
  for (std::size_t at = 0; at < word.size(); ++at)
    rows.push_back(word.substr(at, 1));
  return rows;
}

std::string shown(std::span<const Hunk> hunks) {
  std::string text;
  for (const Hunk &hunk : hunks)
    text += std::format(
        " [{} {}) by [{} {})", hunk.was, hunk.was_end, hunk.now, hunk.now_end);
  return text.empty() ? " alike" : text;
}

// Whether the first text with each hunk's rows put in reads as the second, and no two
// hunks touch, so each says a place of its own.
bool holds(std::string_view was, std::string_view now, std::span<const Hunk> hunks) {
  std::string made;
  std::size_t at = 0;
  for (const Hunk &hunk : hunks) {
    if (hunk.was < at || (at > 0 && hunk.was == at) ||
        (hunk.was == hunk.was_end && hunk.now == hunk.now_end))
      return false;
    made += was.substr(at, hunk.was - at);
    if (made.size() != hunk.now)
      return false;
    made += now.substr(hunk.now, hunk.now_end - hunk.now);
    at = hunk.was_end;
  }
  made += was.substr(std::min(at, was.size()));
  return made == now;
}

// The rows both hold in one order, at most, found the plain way.
std::size_t most_alike(std::string_view was, std::string_view now) {
  std::vector<std::vector<std::size_t>> held(was.size() + 1,
                                             std::vector<std::size_t>(now.size() + 1));
  for (std::size_t i = was.size(); i-- > 0;)
    for (std::size_t j = now.size(); j-- > 0;)
      held[i][j] = was[i] == now[j] ? held[i + 1][j + 1] + 1
                                    : std::max(held[i + 1][j], held[i][j + 1]);
  return held[0][0];
}

} // namespace

void cases(Bench &bench) {
  using Pair = std::pair<std::string_view, std::string_view>;
  bench.check("Differs.h/differing", [](Rows &rows) {
    for (const auto &[was, now] : {Pair{"", ""},
                                   {"abc", "abc"},
                                   {"", "ab"},
                                   {"ab", ""},
                                   {"abc", "xabc"},
                                   {"abc", "abcx"},
                                   {"abc", "abxc"},
                                   {"abc", "bc"},
                                   {"abc", "ab"},
                                   {"abc", "ac"},
                                   {"abc", "axc"},
                                   {"abc", "xyz"},
                                   {"abcdef", "axcdyf"},
                                   {"abcdef", "defabc"},
                                   {"a}", "a}b}"},
                                   {"a}b}", "a}"},
                                   {"aaaa", "aa"},
                                   {"aabb", "abab"}})
      rows.row(std::format("\"{}\" to \"{}\" ->{}",
                           was,
                           now,
                           shown(::differing(rows_of(was), rows_of(now)))));
    // Rows none alone of its kind: a few changed far apart are told apart, and past the
    // steps taken, the run is changed whole.
    const std::string many(4000, 'a');
    std::string few = many;
    few[100] = few[3900] = 'b';
    std::string more = many;
    for (std::size_t at = 0; at < more.size(); at += 2)
      more[at] = 'b';
    rows.row(std::format("4000 rows alike, two of them changed ->{}",
                         shown(::differing(rows_of(many), rows_of(few)))));
    rows.row(std::format("4000 rows alike, each second one changed ->{}",
                         shown(::differing(rows_of(many), rows_of(more)))));
  });
  bench.check("Differs.h/differing, texts at random", [](Rows &rows) {
    std::mt19937 random(7);
    std::size_t wrong = 0;
    std::size_t longer = 0;
    constexpr std::size_t texts = 4000;
    for (std::size_t text = 0; text < texts; ++text) {
      const std::size_t kinds = 2 + random() % 24;
      const auto word = [&] {
        std::string made(random() % 14, 'a');
        for (char &letter : made)
          letter = static_cast<char>('a' + random() % kinds);
        return made;
      };
      const std::string was = word();
      const std::string now = word();
      const std::vector<Hunk> hunks = ::differing(rows_of(was), rows_of(now));
      wrong += holds(was, now, hunks) ? 0 : 1;
      std::size_t gone = 0;
      for (const Hunk &hunk : hunks)
        gone += hunk.was_end - hunk.was;
      longer += was.size() - gone < most_alike(was, now) ? 1 : 0;
    }
    rows.row(std::format("of {} pairs, {} give another text", texts, wrong));
    rows.row(std::format("of {} pairs, {} keep fewer rows than could stay, as rows alone "
                         "of their kind match first",
                         texts,
                         longer));
  });
  bench.check("Differs.h/signs_of", [](Rows &rows) {
    struct Case {
      std::string_view commit, disk, now;
    };
    for (const auto &[commit, disk, now] : {Case{"abc", "abc", "abc"},
                                            {"abc", "abxc", "abxc"},
                                            {"abc", "abc", "abxc"},
                                            {"abc", "axbc", "axbyc"},
                                            {"abc", "ac", "ac"},
                                            {"abc", "abc", "ab"},
                                            {"abc", "bc", "bc"},
                                            {"abc", "axc", "axc"},
                                            {"abc", "abc", "axyc"},
                                            {"abc", "abx", "abc"},
                                            {"abcd", "d", "bd"},
                                            {"abcde", "abd", "abd"}}) {
      const std::vector<Hunk> unsaved = ::differing(rows_of(disk), rows_of(now));
      const std::vector<Hunk> uncommitted = ::differing(rows_of(commit), rows_of(now));
      std::string said;
      for (const Sign &sign : ::signs_of(now.size(), unsaved, uncommitted, uncommitted))
        said += std::format(" {}{}",
                            sign.gone ? "-" : "",
                            sign.added == Sign::Added::unsaved       ? "u"
                            : sign.added == Sign::Added::uncommitted ? "+"
                                                                     : ".");
      rows.row(std::format(
          "commit \"{}\", disk \"{}\", shown \"{}\" ->{}", commit, disk, now, said));
    }
  });
  bench.check("Differs.h/carried", [](Rows &rows) {
    // The letters of the first text in capitals are its marked rows.
    for (const auto &[was, now] : {Pair{"", ""},
                                   {"aBc", "aBc"},
                                   {"aBc", "xaBc"},
                                   {"aBc", "aBxc"},
                                   {"aBc", "axc"},
                                   {"aBCd", "aCd"},
                                   {"abC", "abCx"},
                                   {"ABC", ""},
                                   {"ABC", "xyz"}}) {
      std::vector<bool> marks;
      for (const char letter : was)
        marks.push_back(letter >= 'A' && letter <= 'Z');
      std::string said;
      for (const bool mark :
           ::carried(marks, ::differing(rows_of(was), rows_of(now)), now.size()))
        said += mark ? '+' : '.';
      rows.row(std::format("\"{}\" to \"{}\" -> \"{}\"", was, now, said));
    }
  });
}

} // namespace VP::bench
