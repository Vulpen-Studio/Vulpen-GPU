#pragma once

#include "contracts/Item.h"
#include "contracts/Rect.h"
#include "runtime/Text.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

// "Let every man abide in the same calling wherein he was called." 1 Corinthians 7:20

// The order of a strip's tabs, and where one dragged among them goes: the list lays them
// out by it and draws the line where the tab would go, and the hit sends the line that
// puts it there, so what is lit is what a let-go does (C02). A tab is an Item with those
// joined to it, as the words of where a graph is; one its Items mark end, as a project's
// along the menubar, stays at the strip's end, and none is dragged there.

// Pixels the pointer goes from a press before it drags, so a hand that moves as it
// presses still presses the button; a strip's list and its hit, and the docking-pointer
// part, count alike, as a tab is a button, a thing to sort and its panel's grip.
constexpr float drag_from = 16.0f;
// The param of a strip's list naming its tabs in the order a person put them in, by their
// keys, joined by commas.
constexpr std::string_view order_param = "order";

// How the content a node hands its tabs to names it in a strip: the last two parts of the
// node's name, as terminal2.command-line, so a desk kept under another name keeps it.
inline std::string_view tab_key(std::string_view node) {
  const std::size_t last = node.rfind('.');
  const std::size_t before = last == 0 || last == std::string_view::npos
                                 ? std::string_view::npos
                                 : node.rfind('.', last - 1);
  return before == std::string_view::npos ? node : node.substr(before + 1);
}

// The Items a strip orders: those before the first marked end.
inline std::span<const VP_VIEW::Item> sorted_of(std::span<const VP_VIEW::Item> items) {
  const auto ends = std::ranges::find(items, true, &VP_VIEW::Item::end);
  return items.first(static_cast<std::size_t>(ends - items.begin()));
}

// The Item after a tab, its first Item's place given.
inline std::size_t past_tab(std::span<const VP_VIEW::Item> items, std::size_t at) {
  do
    ++at;
  while (at < items.size() && items[at].joined);
  return at;
}

// The first Item of the tab an Item is in.
inline std::size_t tab_of(std::span<const VP_VIEW::Item> items, std::size_t at) {
  while (at > 0 && items[at].joined)
    --at;
  return at;
}

// The Items in the order the strip shows them, each once, by their places among those
// given, into sequence, which keeps its room from frame to frame (CPP10): the tabs named
// take the places those tabs have among the rest, in the order named, so one not named,
// as a tab just opened, stays where its content lists it.
inline void in_order(std::span<const VP_VIEW::Item> items,
                     std::span<const std::string> named,
                     std::vector<std::size_t> &sequence) {
  sequence.clear();
  // The first Item of a key's tab; none where no tab has it. Of two with one key, only
  // the first is that tab.
  const auto place_of = [&](std::string_view key) {
    const auto found = std::ranges::find(items, key, &VP_VIEW::Item::key);
    return static_cast<std::size_t>(found - items.begin());
  };
  std::size_t next = 0;
  for (std::size_t at = 0; at < items.size(); at = past_tab(items, at)) {
    std::size_t shown = at;
    if (const std::string &key = items[at].key;
        !key.empty() && place_of(key) == at &&
        std::ranges::find(named, key) != named.end()) {
      while (place_of(named[next]) == items.size() ||
             std::ranges::find(named.first(next), named[next]) != named.first(next).end())
        ++next;
      shown = place_of(named[next++]);
    }
    for (std::size_t each = shown; each < past_tab(items, shown); ++each)
      sequence.push_back(each);
  }
}

// A place between a strip's tabs: the place in its sequence of the tab after it, or the
// sequence's end; and where the line showing it goes, across the strip.
struct Gap {
  std::size_t before = 0;
  std::int32_t at = 0;
};

// The place between the tabs nearest a point across the strip: after each tab whose
// middle is before the point, of those that show, as rects[i] is where items[i] does.
inline Gap gap_at(std::span<const VP_VIEW::Item> items,
                  std::span<const VP_VIEW::Rect> rects,
                  std::span<const std::size_t> sequence,
                  std::int32_t strip,
                  float point) {
  Gap gap{.before = 0, .at = strip};
  bool any = false;
  for (std::size_t from = 0; from < sequence.size();) {
    std::size_t to = from;
    std::optional<std::int32_t> left;
    std::int32_t right = 0;
    do {
      if (sequence[to] < rects.size() && rects[sequence[to]].extent.x != 0) {
        const VP_VIEW::Rect &rect = rects[sequence[to]];
        left = left.value_or(rect.offset.x);
        right = rect.offset.x + static_cast<std::int32_t>(rect.extent.x);
      }
      ++to;
    } while (to < sequence.size() && items[sequence[to]].joined);
    if (left) {
      if (!any)
        gap = {.before = from, .at = *left};
      any = true;
      if (point <= static_cast<float>(*left + right) / 2.0f)
        return gap;
      gap = {.before = to, .at = right};
    }
    from = to;
  }
  return gap;
}

// The last word of a line, in quotes with its blanks, as the command port parts it; none
// for a blank line.
inline std::string_view last_word(std::string_view line) {
  const std::vector<std::string_view> words = VP::words_in(line);
  return words.empty() ? std::string_view() : words.back();
}

// What names a tab to a line that moves it: its key, or, for one its content orders, the
// last word of its move, as a file's path; empty for one nothing names, as an editor's
// that holds no file.
inline std::string_view tab_word(const VP_VIEW::Item &item) {
  return item.key.empty() ? VP::unquoted(last_word(item.move))
                          : std::string_view(item.key);
}

// Whether two moves are of one kind, as two files' tab move, by all but their last word.
inline bool moves_alike(std::string_view one, std::string_view other) {
  const std::string_view word = last_word(one);
  const std::string_view last = last_word(other);
  return word.size() < one.size() && last.size() < other.size() &&
         one.substr(0, one.size() - word.size()) ==
             other.substr(0, other.size() - last.size());
}

// Where a tab dragged goes, let go at a point across its strip, and, for one its content
// orders by its move, the tab whose place it takes; none where that changes nothing, or
// for a tab that stays where it is listed. dragged is the tab's first Item.
struct Resorted {
  Gap gap;
  std::optional<std::size_t> onto;
};
inline std::optional<Resorted> going_to(std::span<const VP_VIEW::Item> items,
                                        std::span<const VP_VIEW::Rect> rects,
                                        std::span<const std::size_t> sequence,
                                        std::size_t dragged,
                                        std::int32_t strip,
                                        float point) {
  const auto found = std::ranges::find(sequence, dragged);
  if (found == sequence.end())
    return std::nullopt;
  const VP_VIEW::Item &item = items[dragged];
  const auto from = static_cast<std::size_t>(found - sequence.begin());
  const std::size_t to = from + past_tab(items, dragged) - dragged;
  const Gap gap = gap_at(items, rects, sequence, strip, point);
  if (gap.before >= from && gap.before <= to)
    return std::nullopt;
  if (!item.key.empty())
    return Resorted{.gap = gap, .onto = std::nullopt};
  const std::size_t onto = sequence[gap.before > from ? gap.before - 1 : gap.before];
  if (item.move.empty() || !moves_alike(item.move, items[onto].move))
    return std::nullopt;
  return Resorted{.gap = gap, .onto = onto};
}

} // namespace
