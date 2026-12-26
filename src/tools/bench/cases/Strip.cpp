#include "shared/Strip.h"

#include "tools/bench/Bench.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The library's shared/Strip.h: the order of a strip's tabs, and where one dragged among
// them goes, which the list draws and the hit sends. A row writes a strip's Items as
// words: a tab by its key; one joined to the tab before it as +; one with no key, as a
// file's, by its move's last word, as :a.txt; and one that stays at the strip's end as
// end.

namespace VP::bench {

namespace {

VP_VIEW::Items strip_of(std::string_view words) {
  VP_VIEW::Items items;
  for (const std::string_view word : words_in(words)) {
    if (word == "+")
      items.push_back({.label = "+", .joined = true});
    else if (word == "end")
      items.push_back({.label = "end", .end = true});
    else if (word.starts_with(':'))
      items.push_back({.move = std::format("tab move {}", word.substr(1))});
    else
      items.push_back({.key = std::string(word)});
  }
  return items;
}

// Each Item 40 wide, side by side in the sequence's order from x 100; one past the count
// shown has no room, as one scrolled out of a strip.
VP_VIEW::Rects laid(std::span<const std::size_t> sequence, std::size_t shown) {
  VP_VIEW::Rects rects(sequence.size());
  for (std::size_t at = 0; at < sequence.size() && at < shown; ++at)
    rects[sequence[at]] = {.offset = {100 + 40 * static_cast<std::int32_t>(at), 0},
                           .extent = {40, 20}};
  return rects;
}

std::vector<std::size_t> ordered(const VP_VIEW::Items &items, std::string_view order) {
  const std::vector<std::string_view> words = words_in(order);
  const std::vector<std::string> named(words.begin(), words.end());
  std::vector<std::size_t> sequence;
  in_order(sorted_of(items), named, sequence);
  return sequence;
}

} // namespace

void cases(Bench &bench) {
  bench.check("Strip.h/tab_key", [](Rows &rows) {
    for (const std::string_view node : {"ide.desks.cli.terminal2.command-line",
                                        "terminal2.command-line",
                                        "graph",
                                        "",
                                        ".",
                                        ".a",
                                        "a.",
                                        "a..b"})
      rows.row(std::format("\"{}\" -> \"{}\"", node, tab_key(node)));
  });

  bench.check("Strip.h/in_order", [](Rows &rows) {
    for (const std::string_view words :
         {"a b + c", "a a b", ":a.txt b c", "a b end c", ""})
      for (const std::string_view order :
           {"", "c a", "c b a", "b b a", "gone c gone a", "end a"}) {
        const VP_VIEW::Items items = strip_of(words);
        std::string places;
        for (const std::size_t at : ordered(items, order))
          places += std::format(" {}", at);
        rows.row(std::format("\"{}\" by \"{}\" ->{}", words, order, places));
      }
  });

  // Across the strip, before it and past it; with every tab in room, two of them, and
  // none.
  bench.check("Strip.h/gap_at", [](Rows &rows) {
    const VP_VIEW::Items items = strip_of("a b + c");
    for (const std::string_view order : {"", "c a"})
      for (const std::size_t shown : {std::size_t{4}, std::size_t{2}, std::size_t{0}})
        for (const float point : {0.0f, 119.0f, 121.0f, 150.0f, 181.0f, 230.0f, 999.0f}) {
          const std::vector<std::size_t> sequence = ordered(items, order);
          const Gap gap = gap_at(items, laid(sequence, shown), sequence, 100, point);
          rows.row(std::format("by \"{}\", {} in room, at {} -> before {}, at {}",
                               order,
                               shown,
                               point,
                               gap.before,
                               gap.at));
        }
  });

  bench.check("Strip.h/moves_alike", [](Rows &rows) {
    for (const std::string_view one :
         {"tab move a.txt", "tab move \"a b.txt\"", "panel move a", "a", ""})
      for (const std::string_view other :
           {"tab move c.txt", "tab move \"c d.txt\"", "c", ""})
        rows.row(std::format("\"{}\" and \"{}\" -> {}, last \"{}\"",
                             one,
                             other,
                             moves_alike(one, other),
                             last_word(one)));
  });

  // Each tab dragged to each place: by keys, and by moves with one of another kind among
  // them.
  bench.check("Strip.h/going_to", [](Rows &rows) {
    for (const std::string_view words : {"a b + c", ":a :b k :c"}) {
      const VP_VIEW::Items items = strip_of(words);
      const std::vector<std::size_t> sequence = ordered(items, "");
      const VP_VIEW::Rects rects = laid(sequence, sequence.size());
      for (std::size_t dragged = 0; dragged < items.size(); ++dragged)
        for (const float point : {100.0f, 145.0f, 185.0f, 225.0f, 300.0f}) {
          if (items[dragged].joined)
            continue;
          const std::optional<Resorted> going =
              going_to(items, rects, sequence, dragged, 100, point);
          rows.row(std::format(
              "\"{}\", {} to {} -> {}",
              words,
              dragged,
              point,
              !going ? std::string("stays")
              : going->onto
                  ? std::format("before {}, onto {}", going->gap.before, *going->onto)
                  : std::format("before {}", going->gap.before)));
        }
    }
    const VP_VIEW::Items items = strip_of("a b");
    rows.row(
        std::format("one not in the sequence -> {}",
                    going_to(items, {}, {}, 1, 0, 0).has_value() ? "goes" : "stays"));
  });
}

} // namespace VP::bench
