#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// Which rows of a text differ from another's, as git's diff tells it, and what a margin
// beside the text says of each row, so an editor shows what a person changed as they type
// it, with no program started.
namespace {

// "For who maketh thee to differ from another? and what hast thou that thou didst not
// receive? now if thou didst receive it, why dost thou glory, as if thou hadst not
// received it?" 1 Corinthians 4:7

// A run of rows gone, from was up to was_end, and the run in its place, from now up to
// now_end: the one is empty where rows were only added, the other where they only went.
struct Hunk {
  std::size_t was = 0;
  std::size_t was_end = 0;
  std::size_t now = 0;
  std::size_t now_end = 0;

  bool operator==(const Hunk &) const = default;
};

// The rows added and gone together between two that match, at most, that are told one by
// one, so a keystroke in a large text never waits on it (C03, A03): the work grows as
// their square. A run of more, with no row alone of its kind in it, counts as changed
// whole.
constexpr std::size_t steps_most = 1 << 10;

// Of the places a row alone of its kind in both texts has in each, those that go on in
// both in one order, as many as there are: the longest run rising in the second, found by
// the least place each length so far ends at.
struct Place {
  std::size_t was = 0;
  std::size_t now = 0;
};
inline std::vector<Place> in_order(const std::vector<Place> &places) {
  constexpr std::size_t none = SIZE_MAX;
  std::vector<std::size_t> ends; // by length less one, the place such a run ends at
  std::vector<std::size_t> before(places.size(), none);
  for (std::size_t at = 0; at < places.size(); ++at) {
    const auto end = std::ranges::lower_bound(
        ends, places[at].now, {}, [&](std::size_t place) { return places[place].now; });
    if (end != ends.begin())
      before[at] = *std::prev(end);
    if (end == ends.end())
      ends.push_back(at);
    else
      *end = at;
  }
  std::vector<Place> kept;
  for (std::size_t at = ends.empty() ? none : ends.back(); at != none; at = before[at])
    kept.push_back(places[at]);
  std::ranges::reverse(kept);
  return kept;
}

// The rows of both texts as numbers, one a kind, from the first row that differs to the
// last, and the hunks found so far, counted from the texts' own first rows.
class Differing {
public:
  Differing(std::span<const std::string_view> was,
            std::span<const std::string_view> now) {
    const std::size_t least = std::min(was.size(), now.size());
    while (_top < least && was[_top] == now[_top])
      ++_top;
    std::size_t bottom = 0;
    while (bottom < least - _top &&
           was[was.size() - 1 - bottom] == now[now.size() - 1 - bottom])
      ++bottom;
    const std::array sides{was.subspan(_top, was.size() - bottom - _top),
                           now.subspan(_top, now.size() - bottom - _top)};
    std::unordered_map<std::string_view, std::uint32_t> kinds;
    std::vector<std::array<std::size_t, 2>> count; // of each kind, in either text
    std::vector<std::size_t> place;                // and where it came last in the second
    for (std::size_t side = 0; side < sides.size(); ++side)
      for (std::size_t row = 0; row < sides[side].size(); ++row) {
        const auto [kind, fresh] =
            kinds.try_emplace(sides[side][row], static_cast<std::uint32_t>(kinds.size()));
        if (fresh) {
          count.push_back({});
          place.push_back(0);
        }
        ++count[kind->second][side];
        place[kind->second] = row;
        _rows[side].push_back(kind->second);
      }
    std::vector<Place> alone;
    for (std::size_t row = 0; row < _rows[0].size(); ++row)
      if (const std::uint32_t kind = _rows[0][row];
          count[kind] == std::array<std::size_t, 2>{1, 1})
        alone.push_back({row, place[kind]});
    Place from;
    for (const Place &match : in_order(alone)) {
      between(from, match);
      from = {match.was + 1, match.now + 1};
    }
    between(from, {_rows[0].size(), _rows[1].size()});
  }

  std::vector<Hunk> hunks;

private:
  // What differs between two places: the rows alike at either end left out, the first
  // ones first, so rows added after some like them show as those after, as git shows
  // them; of the rest, the fewest rows gone and added that make the one of the other, as
  // Myers finds them: with each step more, a row gone or added, how far down the first
  // text each diagonal reaches, a diagonal the rows gone less the rows added.
  void between(Place from, Place to) {
    while (from.was < to.was && from.now < to.now && same(from.was, from.now))
      from = {from.was + 1, from.now + 1};
    while (from.was < to.was && from.now < to.now && same(to.was - 1, to.now - 1))
      to = {to.was - 1, to.now - 1};
    const std::size_t gone = to.was - from.was;
    const std::size_t come = to.now - from.now;
    if (gone == 0 || come == 0)
      return add(from, to);
    // By steps, and in each by the rows gone among them.
    std::vector<std::vector<std::size_t>> reached;
    for (std::size_t steps = 0; steps <= steps_most; ++steps) {
      std::vector<std::size_t> &now = reached.emplace_back(steps + 1);
      for (std::size_t went = 0; went <= steps; ++went) {
        std::size_t was = steps == 0 ? 0 : stepped(reached[steps - 1], went).was;
        while (was < gone && was + steps >= 2 * went && was + steps - 2 * went < come &&
               same(from.was + was, from.now + was + steps - 2 * went))
          ++was;
        now[went] = was;
        if (was >= gone && was + steps >= come + 2 * went)
          return walk(from, reached, went);
      }
    }
    add(from, to);
  }

  // Of the two ways to a diagonal, the one that reaches further down the first text: a
  // row added after a step with as many gone, or a row gone after one with one fewer.
  struct Step {
    std::size_t was = 0;
    bool gone = false;
  };
  static Step stepped(const std::vector<std::size_t> &last, std::size_t went) {
    const bool gone =
        went == last.size() || (went > 0 && last[went - 1] + 1 > last[went]);
    return {gone ? last[went - 1] + 1 : last[went], gone};
  }

  // The steps that reached the end, back from it, each a row gone or added, handed on in
  // the texts' order.
  void walk(Place from,
            const std::vector<std::vector<std::size_t>> &reached,
            std::size_t went) {
    std::vector<std::pair<Place, Place>> each;
    for (std::size_t steps = reached.size() - 1; steps > 0; --steps) {
      const Step step = stepped(reached[steps - 1], went);
      const Place after{from.was + step.was, from.now + step.was + steps - 2 * went};
      went -= step.gone ? 1 : 0;
      each.push_back(
          {step.gone ? Place{after.was - 1, after.now} : Place{after.was, after.now - 1},
           after});
    }
    for (const auto &[start, end] : each | std::views::reverse)
      add(start, end);
  }

  bool same(std::size_t was, std::size_t now) const {
    return _rows[0][was] == _rows[1][now];
  }

  // A run that differs, joined to the one before it where none lies between.
  void add(Place from, Place to) {
    if (from.was == to.was && from.now == to.now)
      return;
    const Hunk hunk{_top + from.was, _top + to.was, _top + from.now, _top + to.now};
    if (!hunks.empty() && hunks.back().was_end == hunk.was &&
        hunks.back().now_end == hunk.now) {
      hunks.back().was_end = hunk.was_end;
      hunks.back().now_end = hunk.now_end;
    } else {
      hunks.push_back(hunk);
    }
  }

  std::size_t _top = 0; // the rows alike before the first that differs
  std::array<std::vector<std::uint32_t>, 2> _rows;
};

// What differs of a text from what it was, by its rows, in order.
inline std::vector<Hunk> differing(std::span<const std::string_view> was,
                                   std::span<const std::string_view> now) {
  return Differing(was, now).hunks;
}

// What a margin says of a row: whether it is not on the disk yet, or on it and not
// committed; and whether rows went where it is.
struct Sign {
  enum class Added : std::uint8_t { no, uncommitted, unsaved } added = Added::no;
  bool gone = false;

  bool operator==(const Sign &) const = default;
};

// The row a margin says of a hunk that rows went at: the first in their place, or the one
// after them, or past the last row, the last.
inline std::size_t gone_at(const Hunk &hunk, std::size_t rows) {
  return std::min(hunk.now, rows - 1);
}

// A Sign a row, from what differs of the rows from the disk's and from the last commit's.
// Rows went from the commit's, or for a text of no commit, from the disk's; a text of
// none of its own, as a new file's is, loses none.
inline std::vector<Sign> signs_of(std::size_t rows,
                                  std::span<const Hunk> unsaved,
                                  std::span<const Hunk> uncommitted,
                                  std::span<const Hunk> gone) {
  std::vector<Sign> signs(rows);
  const auto add = [&](std::span<const Hunk> hunks, Sign::Added added) {
    for (const Hunk &hunk : hunks)
      for (std::size_t row = hunk.now; row < hunk.now_end; ++row)
        signs[row].added = added;
  };
  add(uncommitted, Sign::Added::uncommitted);
  add(unsaved, Sign::Added::unsaved);
  for (const Hunk &hunk : gone)
    if (hunk.was < hunk.was_end)
      signs[gone_at(hunk, rows)].gone = true;
  return signs;
}

// The marks of a text's rows as it is now, from those of what it was: a row that stayed
// keeps its own, and one added since has none, so a mark goes with its row whatever is
// typed around it.
inline std::vector<bool>
carried(const std::vector<bool> &marks, std::span<const Hunk> hunks, std::size_t rows) {
  std::vector<bool> now(rows, false);
  std::size_t was = 0;
  std::size_t row = 0;
  const auto stay = [&](std::size_t until) {
    for (; was < until && row < rows; ++was, ++row)
      now[row] = marks[was];
  };
  for (const Hunk &hunk : hunks) {
    stay(hunk.was);
    was = hunk.was_end;
    row = hunk.now_end;
  }
  stay(marks.size());
  return now;
}

} // namespace
