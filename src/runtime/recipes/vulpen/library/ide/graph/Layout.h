#pragma once

#include "Arranged.h"
#include "Boxes.h"
#include "Ranks.h"
#include "Sizes.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

// Only Graph.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: where each box shows, which the
// graph alone works out, but for the boxes a person placed, and the way each curve runs.
// Both are worked out together, as the lanes widen the gaps between the boxes and the
// tracks push the boxes down.
namespace {

// "And hath put all things under his feet, and gave him to be the head over all things to
// the church," Ephesians 1:22

constexpr std::int32_t column_gap = 4; // in cells, between columns besides their lanes
constexpr std::size_t no_gap = static_cast<std::size_t>(-1); // a track's, in a channel
// How much wider than tall a graph whose columns wrap aims to be, as a window is.
constexpr float wrap_aspect = 1.6f;

// Where the graph alone puts its first box: a line in from the left and a line down, so
// a home that fits shows the boxes as far in.
glm::ivec2 margin_of() {
  return glm::ivec2(line_spacing);
}

// A curve's run between two boxes, from the one holding its writer to the one holding its
// reader, back when it runs against the columns, as one closing a cycle does.
struct Leg {
  std::size_t writer = 0;
  std::size_t reader = 0;
  bool back = false;
  // The gap it turns in after its writer, a gap before each column and one after the
  // last, and the one before its reader, the same where it turns once.
  std::size_t out = 0;
  std::size_t in = 0;
};

// The way of a connection past a column between its writer's and its reader's, over the
// column's boxes, under them or between two, which its curves share: how far down, and
// how many boxes of the column are over it. One of its ends says where it leaves.
struct Way {
  std::size_t wire = 0;
  std::size_t column = 0;
  std::size_t end = 0;
  std::size_t under = 0;
  float at = 0.0f;
  float from = 0.0f; // how far down it comes to the column
};

// A connection's lane in a gap, how far across from the graph's left; or its track in the
// channel above the columns or below them, how far down from its top. Its curves share
// it.
struct Lane {
  std::size_t wire = 0;
  std::size_t gap = no_gap;
  float at = 0.0f;
};

// An end's waypoints, the places its curve passes from the graph's top left at zoom 1,
// straight from each to the next, among all of them.
struct Route {
  std::size_t first = 0;
  std::size_t count = 0;
};

// A connection as it is laid out: the height it leaves at, which picks the channel nearer
// it; and, if a leg of it runs back, its track, the gaps the track spans, its channel and
// its number.
struct Wire {
  std::size_t wire = 0;
  float from = 0.0f;
  bool tracked = false;
  std::size_t first = 0;
  std::size_t last = 0;
  bool above = false;
  std::size_t track = 0;
};

// A connection's turn in a gap, as the lanes there are ordered: the heights it comes to
// the lane from at the lane's left and goes on to at its right, summed, then their
// means, and how far it spans.
struct Turn {
  std::size_t wire = 0;
  std::size_t gap = 0;
  float left = 0.0f;
  std::uint32_t lefts = 0;
  float right = 0.0f;
  std::uint32_t rights = 0;
  float low = 0.0f;
  float high = 0.0f;
};

// The graph's layout: each box as large as its rows, and those joined by a curve in
// columns, a box a column past every box it reads from, each column in the order its
// curves cross the least and each box near the height of what it is joined to (Ranks.h);
// the others in a block under them; a box a person placed where they put it. And each
// curve's way: it turns only in the lanes of the gaps between columns, runs past a column
// on a way of its own between two of its boxes, and back only along a track of the
// channel above the columns or below them, the gaps, the ways and the channels as wide as
// what they hold; so it runs over no box and no other's lane.
class Layout {
public:
  void lay_out(const Boxes &boxes,
               const Arranged &arranged,
               std::span<const Shows> shows,
               glm::uvec2 scrolled,
               glm::uvec2 cell) {
    const std::size_t count = boxes.boxes.size();
    _placed.assign(count, {});
    // Cleared, not made anew, so a layout allocates nothing once they grew (CPP10).
    _lanes.clear();
    legs(boxes);
    for (std::size_t box = 0; box < count; ++box)
      _placed[box] = size(boxes,
                          box,
                          arranged,
                          box < shows.size() ? shows[box] : Shows{},
                          scrolled,
                          cell);
    if (count != 0)
      columns(boxes, arranged, cell);
    route(boxes, cell);
  }

  std::span<const Placed> placed() const {
    return _placed;
  }
  // A curve's way, by its end, through the waypoints.
  std::span<const Route> routes() const {
    return _routes;
  }
  std::span<const glm::vec2> waypoints() const {
    return _waypoints;
  }
  float row_in(std::size_t box, std::size_t row, glm::uvec2 cell) const {
    return ::row_in(_placed[box], row, cell);
  }

private:
  // Each end's leg, by the end. Then which run against the columns: a depth-first walk
  // from each box in turn finds those leading back to a box it is still walking from.
  void legs(const Boxes &boxes) {
    _legs.clear();
    for (const End &end : boxes.ends)
      _legs.push_back({.writer = end.from, .reader = end.to});
    _walked.assign(boxes.boxes.size(), Walk::not_yet);
    for (std::size_t box = 0; box < boxes.boxes.size(); ++box)
      if (_walked[box] == Walk::not_yet)
        walk(box);
  }

  enum class Walk : std::uint8_t { not_yet, walking, walked };

  void walk(std::size_t box) {
    _walked[box] = Walk::walking;
    for (Leg &leg : _legs)
      if (leg.writer == box) {
        if (_walked[leg.reader] == Walk::walking)
          leg.back = true;
        else if (_walked[leg.reader] == Walk::not_yet)
          walk(leg.reader);
      }
    _walked[box] = Walk::walked;
  }

  // A box a column past every box that it reads from, each column as wide as its widest
  // box, and each gap as wide as its lanes and a column's gap; the boxes no curve joins
  // under them. Where a person placed a box, each shows where it was placed or the graph
  // alone put it, and the columns the curves keep to are the runs of boxes whose widths
  // meet, left to right.
  void columns(const Boxes &boxes, const Arranged &arranged, glm::uvec2 cell) {
    _joined.assign(_placed.size(), false);
    for (const Leg &leg : _legs)
      _joined[leg.writer] = _joined[leg.reader] = true;
    const std::size_t count = wrap(order(), cell);
    const glm::ivec2 start = margin_of();
    find_ways(boxes);
    rank(boxes, count, cell, start);
    const bool moved = std::ranges::any_of(
        boxes.boxes, [&](const Box &box) { return arranged.places.contains(box.name); });
    const std::int32_t bottom = moved ? foot() : channels(boxes, cell, start, false);
    widen(count, cell, start);
    apart(cell, start, bottom);
    place(boxes, arranged);
    if (moved) {
      const std::size_t met = runs();
      find_ways(boxes);
      channels(boxes, cell, start, true);
      spread(met, cell);
    }
  }

  // Each box at its column's left, or where a person placed it. Beside boxes placed,
  // those the graph alone puts, as a view loaded or a node added since, keep their
  // columns but start a line under the boxes placed, at their left, not where the graph
  // starts with none placed, which the boxes placed may lie far from; what lies outside
  // keeps its side.
  void place(const Boxes &boxes, const Arranged &arranged) {
    constexpr std::int32_t far = std::numeric_limits<std::int32_t>::max();
    glm::ivec2 placed_from(far, -far); // the boxes placed: their left, and their bottom
    glm::ivec2 alone_from(far);        // the boxes the graph alone puts: their top left
    for (std::size_t box = 0; box < _placed.size(); ++box) {
      Placed &placed = _placed[box];
      if (_joined[box])
        placed.at.x = _lefts[placed.column];
      const auto found = arranged.places.find(boxes.boxes[box].name);
      if (found != arranged.places.end())
        placed.at = found->second;
      if (!boxes.boxes[box].role)
        continue;
      const glm::ivec2 end = placed.at + glm::ivec2(placed.extent);
      if (found == arranged.places.end())
        alone_from = glm::min(alone_from, placed.at);
      else
        placed_from = {std::min(placed_from.x, placed.at.x),
                       std::max(placed_from.y, end.y)};
    }
    if (placed_from.x == far || alone_from.x == far)
      return;
    const glm::ivec2 by = placed_from + glm::ivec2(0, line_spacing) - alone_from;
    for (std::size_t box = 0; box < _placed.size(); ++box)
      if (boxes.boxes[box].role && !arranged.places.contains(boxes.boxes[box].name))
        _placed[box].at += by;
  }

  // The ways the connections take past the columns between their writers and their
  // readers, a connection one a column, by connection and column; none for a leg running
  // back, which a track takes.
  void find_ways(const Boxes &boxes) {
    _ways.clear();
    for (std::size_t end = 0; end < _legs.size(); ++end) {
      Leg &leg = _legs[end];
      leg.out = _placed[leg.writer].column + 1;
      leg.in = _placed[leg.reader].column;
      for (std::size_t column = leg.out; column < leg.in; ++column)
        _ways.push_back({.wire = boxes.ends[end].wire, .column = column, .end = end});
    }
    const auto order = [](const Way &way) { return std::pair(way.wire, way.column); };
    std::ranges::stable_sort(_ways, {}, order);
    const auto twice = std::ranges::unique(_ways, {}, order);
    _ways.erase(twice.begin(), twice.end());
  }

  // A connection's way past a column; it is there, as find_ways found it.
  std::size_t way_of(std::size_t wire, std::size_t column) const {
    const auto found =
        std::ranges::lower_bound(_ways, std::pair(wire, column), {}, [](const Way &way) {
          return std::pair(way.wire, way.column);
        });
    return static_cast<std::size_t>(found - _ways.begin());
  }

  // Each column as wide as its widest box, its boxes and the ways past it ordered and set
  // apart as Ranks does, from the first line down.
  void rank(const Boxes &boxes, std::size_t count, glm::uvec2 cell, glm::ivec2 start) {
    _widths.assign(count, 0);
    _rungs.clear();
    _rung_of.assign(_placed.size(), 0);
    for (std::size_t box = 0; box < _placed.size(); ++box) {
      if (!_joined[box])
        continue;
      const Placed &placed = _placed[box];
      _widths[placed.column] =
          std::max(_widths[placed.column], static_cast<std::int32_t>(placed.extent.x));
      _rung_of[box] = _rungs.size();
      _rungs.push_back(
          {.column = placed.column, .height = static_cast<float>(placed.extent.y)});
    }
    const std::size_t first_way = _rungs.size();
    for (const Way &way : _ways)
      _rungs.push_back({.column = way.column, .way = true});
    _ties.clear();
    // From its writer, or its way past the column before.
    const auto tie = [&](std::size_t end, std::size_t column, std::size_t to, float at) {
      const Leg &leg = _legs[end];
      const std::size_t wire = boxes.ends[end].wire;
      if (column == leg.out)
        _ties.push_back({.left = _rung_of[leg.writer],
                         .leaves = row_in(leg.writer, boxes.ends[end].from_row, cell),
                         .right = to,
                         .reaches = at});
      else
        _ties.push_back(
            {.left = first_way + way_of(wire, column - 1), .right = to, .reaches = at});
    };
    for (std::size_t way = 0; way < _ways.size(); ++way)
      tie(_ways[way].end, _ways[way].column, first_way + way, 0.0f);
    for (std::size_t end = 0; end < _legs.size(); ++end)
      if (_legs[end].out <= _legs[end].in)
        tie(end,
            _legs[end].in,
            _rung_of[_legs[end].reader],
            row_in(_legs[end].reader, boxes.ends[end].to_row, cell));
    constexpr auto line = static_cast<float>(line_spacing);
    _ranks.rank(_rungs, _ties, count, static_cast<float>(cell.x), line);
    float top = std::numeric_limits<float>::max();
    for (const Rung &rung : _rungs)
      top = std::min(top, rung.at);
    top = std::floor(top / line) * line;
    for (std::size_t box = 0; box < _placed.size(); ++box)
      if (_joined[box])
        _placed[box].at.y =
            start.y + static_cast<std::int32_t>(_rungs[_rung_of[box]].at - top);
    for (std::size_t way = 0; way < _ways.size(); ++way)
      _ways[way].under = _rungs[first_way + way].under;
  }

  // Where the boxes in the columns start.
  std::int32_t head() const {
    std::int32_t top = std::numeric_limits<std::int32_t>::max();
    for (std::size_t box = 0; box < _placed.size(); ++box)
      if (_joined[box])
        top = std::min(top, _placed[box].at.y);
    return top;
  }

  // Where they end.
  std::int32_t foot() const {
    std::int32_t bottom = std::numeric_limits<std::int32_t>::lowest();
    for (std::size_t box = 0; box < _placed.size(); ++box)
      if (_joined[box])
        bottom = std::max(
            bottom, _placed[box].at.y + static_cast<std::int32_t>(_placed[box].extent.y));
    return bottom;
  }

  // The boxes no curve joins, in a block under the columns, two lines from what lies
  // lowest there, or alone: as they came, down a column and on beside it, the block as
  // wide as the columns, or as wide as wrap_aspect makes it where that is wider.
  void apart(glm::uvec2 cell, glm::ivec2 start, std::int32_t bottom) {
    const auto across = static_cast<std::int32_t>(column_gap * cell.x);
    float room = 0.0f;
    std::int32_t tallest = 0;
    bool joined = false;
    for (std::size_t box = 0; box < _placed.size(); ++box) {
      joined = joined || _joined[box];
      if (_joined[box])
        continue;
      const glm::ivec2 extent(_placed[box].extent);
      room += static_cast<float>(extent.x + across) *
              static_cast<float>(extent.y + line_spacing);
      tallest = std::max(tallest, extent.y);
    }
    const float wide = std::max(
        std::sqrt(room * wrap_aspect),
        joined ? static_cast<float>(_lefts.back() + _widths.back() - start.x) : 0.0f);
    const std::int32_t reach =
        std::max(tallest, wide > 0.0f ? static_cast<std::int32_t>(room / wide) : 0);
    const std::int32_t top = joined ? on_lines(bottom) + 2 * line_spacing : start.y;
    glm::ivec2 at(start.x, top);
    std::int32_t widest = 0;
    for (std::size_t box = 0; box < _placed.size(); ++box) {
      if (_joined[box])
        continue;
      const glm::ivec2 extent(_placed[box].extent);
      if (at.y != top && at.y + extent.y > top + reach) {
        at = {on_lines(at.x + widest + across), top};
        widest = 0;
      }
      _placed[box].at = at;
      at.y += extent.y + line_spacing;
      widest = std::max(widest, extent.x);
    }
  }

  // Where a person placed boxes, each box's column the run of boxes, left to right, whose
  // widths meet, so the gaps between the runs are free; each run's left and width. A box
  // lying across the gap between two runs joins the one its middle is nearest, rather
  // than make one of both, whose curves would all run back; and a box no curve joins is
  // in none. Returns how many runs there are.
  std::size_t runs() {
    constexpr auto none = static_cast<std::size_t>(-1);
    _sorted.clear();
    for (std::size_t box = 0; box < _placed.size(); ++box)
      if (_joined[box])
        _sorted.push_back(box);
    std::ranges::stable_sort(
        _sorted, {}, [&](std::size_t box) { return _placed[box].at.x; });
    _across.assign(_placed.size(), false);
    std::size_t count = runs_without(none);
    for (const std::size_t box : _sorted)
      if (const std::size_t parted = runs_without(box); parted > count) {
        _across[box] = true;
        count = parted;
      }
    runs_without(none);
    for (const std::size_t box : _sorted) {
      Placed &placed = _placed[box];
      const auto middle = placed.at.x + static_cast<std::int32_t>(placed.extent.x) / 2;
      std::int32_t least = std::numeric_limits<std::int32_t>::max();
      for (std::size_t run = 0; run < count; ++run) {
        const std::int32_t off =
            std::max({_lefts[run] - middle, middle - _lefts[run] - _widths[run], 0});
        if (off < least) {
          least = off;
          placed.column = run;
        }
      }
    }
    return count;
  }

  // The runs of the boxes that lie across no gap, one more left out, as if it did.
  std::size_t runs_without(std::size_t left_out) {
    _lefts.clear();
    _widths.clear();
    for (const std::size_t box : _sorted) {
      if (_across[box] || box == left_out)
        continue;
      const std::int32_t left = _placed[box].at.x;
      const std::int32_t right = left + static_cast<std::int32_t>(_placed[box].extent.x);
      if (_lefts.empty() || left >= _lefts.back() + _widths.back()) {
        _lefts.push_back(left);
        _widths.push_back(0);
      }
      _widths.back() = std::max(_widths.back(), right - _lefts.back());
    }
    return _lefts.size();
  }

  // Where a person placed boxes, each gap's lanes a lane apart in its middle, or spread
  // across it where it is narrower; before the first run and after the last, a lane
  // apart from it.
  void spread(std::size_t count, glm::uvec2 cell) {
    const auto lane = static_cast<float>(cell.x);
    _gaps.assign(count + 1, 0); // its lanes, for now
    for (const Lane &placed : _lanes)
      if (placed.gap != no_gap)
        ++_gaps[placed.gap];
    _ins.assign(count + 1, 0);
    for (Lane &placed : _lanes) {
      if (placed.gap == no_gap)
        continue;
      const std::size_t gap = placed.gap;
      const auto lanes = static_cast<float>(_gaps[gap]);
      const auto nth = static_cast<float>(_ins[gap]++);
      if (gap == 0) {
        placed.at = static_cast<float>(_lefts.front()) - (lanes - nth) * lane;
        continue;
      }
      const auto left = static_cast<float>(_lefts[gap - 1] + _widths[gap - 1]);
      const float room =
          gap == count ? (lanes + 1.0f) * lane : static_cast<float>(_lefts[gap]) - left;
      const float step = std::min(lane, room / (lanes + 1.0f));
      placed.at = left + (room - (lanes - 1.0f) * step) / 2.0f + nth * step;
    }
  }

  // Each box a column past every box that it reads from, a leg closing a cycle ordering
  // none; then, from the last column back, one more boxes read than it reads itself moved
  // on to the column before the first that does, so what it hands on runs no farther
  // than it must. Returns how many columns there are.
  std::size_t order() {
    for (std::size_t round = 0; round < _placed.size(); ++round) {
      bool moved = false;
      for (const Leg &leg : _legs)
        if (!leg.back && _placed[leg.reader].column < _placed[leg.writer].column + 1) {
          _placed[leg.reader].column = _placed[leg.writer].column + 1;
          moved = true;
        }
      if (!moved)
        break;
    }
    std::size_t count = 0;
    for (std::size_t box = 0; box < _placed.size(); ++box)
      if (_joined[box])
        count = std::max(count, _placed[box].column + 1);
    for (std::size_t column = count; column-- > 0;)
      for (std::size_t box = 0; box < _placed.size(); ++box)
        if (_joined[box] && _placed[box].column == column)
          move_on(box, count);
    return count;
  }

  void move_on(std::size_t box, std::size_t count) {
    std::size_t nearest = count;
    std::size_t reads = 0;
    std::size_t readers = 0;
    for (const Leg &leg : _legs) {
      if (leg.back)
        continue;
      reads += leg.reader == box ? 1 : 0;
      readers += leg.writer == box ? 1 : 0;
      if (leg.writer == box)
        nearest = std::min(nearest, _placed[leg.reader].column);
    }
    if (readers > reads)
      _placed[box].column = std::max(_placed[box].column, nearest - 1);
  }

  // A column taller than the graph should be goes on beside itself, a box at a time, as
  // many that one box reads stand in the first, so it reads as a block rather than a
  // tower; the columns after it move right, so every connection and relation still runs
  // left to right. A column may reach as tall as a graph as large as its boxes and the
  // room between them would be at wrap_aspect, or its tallest box. Returns how many
  // columns there are.
  std::size_t wrap(std::size_t count, glm::uvec2 cell) {
    const auto across = static_cast<float>(column_gap * cell.x);
    float room = 0.0f;
    std::int32_t tallest = 0;
    for (std::size_t box = 0; box < _placed.size(); ++box) {
      if (!_joined[box])
        continue;
      const Placed &placed = _placed[box];
      const auto tall = static_cast<std::int32_t>(placed.extent.y) + line_spacing;
      room += (static_cast<float>(placed.extent.x) + across) * static_cast<float>(tall);
      tallest = std::max(tallest, static_cast<std::int32_t>(placed.extent.y));
    }
    const std::int32_t reach =
        std::max(tallest, static_cast<std::int32_t>(std::sqrt(room / wrap_aspect)));
    _wrapped.assign(_placed.size(), 0);
    std::size_t next = 0; // the first column of those a column wraps into
    for (std::size_t column = 0; column < count; ++column) {
      std::size_t beside = 0;
      std::int32_t down = 0;
      for (std::size_t box = 0; box < _placed.size(); ++box) {
        if (!_joined[box] || _placed[box].column != column)
          continue;
        const auto tall = static_cast<std::int32_t>(_placed[box].extent.y) + line_spacing;
        if (down > 0 && down + tall > reach) {
          ++beside;
          down = 0;
        }
        _wrapped[box] = next + beside;
        down += tall;
      }
      next += beside + 1;
    }
    for (std::size_t box = 0; box < _placed.size(); ++box)
      _placed[box].column = _wrapped[box];
    return next;
  }

  // How far down each connection passes each column: on at the height it comes to it, or
  // as near that as the boxes over it and under it and the others between those leave it,
  // a lane from each, or closer where they are less far apart; between the boxes the
  // order gave it, or, where a person placed the boxes, wherever there is room nearest.
  void pass(const Boxes &boxes, glm::uvec2 cell, bool moved) {
    std::size_t count = 0;
    for (const Way &way : _ways)
      count = std::max(count, way.column + 1);
    for (std::size_t column = 0; column < count; ++column) {
      stand(column, moved);
      _passing.clear();
      for (std::size_t at = 0; at < _ways.size(); ++at) {
        Way &way = _ways[at];
        if (way.column != column)
          continue;
        way.from = comes_at(boxes, way.end, column, cell);
        if (moved)
          way.under = room_near(way.from, static_cast<float>(cell.x));
        _passing.push_back(at);
      }
      std::ranges::stable_sort(_passing, {}, [&](std::size_t at) {
        return std::pair(_ways[at].under, _ways[at].from);
      });
      for (std::size_t at = 0; at < _passing.size();) {
        std::size_t end = at;
        while (end < _passing.size() &&
               _ways[_passing[end]].under == _ways[_passing[at]].under)
          ++end;
        between(std::span(_passing).subspan(at, end - at), static_cast<float>(cell.x));
        at = end;
      }
    }
  }

  // What stands in a column from its top down, boxes over each other as one: the boxes
  // the graph alone put there, or, where a person placed them, all that lie across it.
  void stand(std::size_t column, bool moved) {
    _stands.clear();
    for (std::size_t box = 0; box < _placed.size(); ++box) {
      const Placed &placed = _placed[box];
      const glm::ivec2 end = placed.at + glm::ivec2(placed.extent);
      if (moved ? placed.at.x < _lefts[column] + _widths[column] && end.x > _lefts[column]
                : _joined[box] && placed.column == column)
        _stands.emplace_back(placed.at.y, end.y);
    }
    std::ranges::sort(_stands, {}, [](const glm::vec2 &span) { return span.x; });
    std::size_t kept = 0;
    for (std::size_t at = 1; at < _stands.size(); ++at)
      if (_stands[at].x <= _stands[kept].y)
        _stands[kept].y = std::max(_stands[kept].y, _stands[at].y);
      else
        _stands[++kept] = _stands[at];
    if (!_stands.empty())
      _stands.resize(kept + 1);
  }

  // The room over one that stands in the column, or under the last: from where to where.
  glm::vec2 room_at(std::size_t under) const {
    constexpr float far = std::numeric_limits<float>::max() / 4.0f;
    return {under == 0 ? -far : _stands[under - 1].y,
            under >= _stands.size() ? far : _stands[under].x};
  }

  // The room nearest a height that holds a lane either side of one.
  std::size_t room_near(float at, float lane) const {
    std::size_t nearest = 0;
    float least = std::numeric_limits<float>::max();
    for (std::size_t under = 0; under <= _stands.size(); ++under) {
      const glm::vec2 room = room_at(under);
      if (room.y - room.x < 2.0f * lane)
        continue;
      const float off = std::abs(std::clamp(at, room.x + lane, room.y - lane) - at);
      if (off < least) {
        least = off;
        nearest = under;
      }
    }
    return nearest;
  }

  // Ways past a column in one room, in the order they come to it.
  void between(std::span<const std::size_t> ways, float lane) {
    const glm::vec2 room = room_at(std::min(_ways[ways.front()].under, _stands.size()));
    const auto count = static_cast<float>(ways.size());
    const float step = std::min(lane, (room.y - room.x) / (count + 1.0f));
    _runs.clear();
    for (std::size_t at = 0; at < ways.size(); ++at)
      _runs.add(_ways[ways[at]].from - static_cast<float>(at) * step, 1.0f);
    _runs.each([&](std::size_t at, float run) {
      Way &way = _ways[ways[at]];
      way.at = std::clamp(run, room.x + step, room.y - count * step) +
               static_cast<float>(at) * step;
      if (std::abs(way.at - way.from) < 0.5f)
        way.at = way.from; // on as it came, a float's error off
    });
  }

  // How far down a connection comes to a column: as it passed the one before, or as it
  // left its writer.
  float comes_at(const Boxes &boxes,
                 std::size_t end,
                 std::size_t column,
                 glm::uvec2 cell) const {
    return column == _legs[end].out ? leaves_at(boxes.ends[end], cell)
                                    : _ways[way_of(boxes.ends[end].wire, column - 1)].at;
  }

  // The connections, their ways and their tracks, the channel above the columns pushing
  // all of it down, and their turns. Where a person placed the boxes, they stay, as there
  // is room above them. Returns where all of it ends.
  std::int32_t
  channels(const Boxes &boxes, glm::uvec2 cell, glm::ivec2 start, bool moved) {
    pass(boxes, cell, moved);
    gather(boxes, cell);
    if (_legs.empty())
      return start.y;
    auto top = static_cast<float>(head());
    auto bottom = static_cast<float>(foot());
    for (const Way &way : _ways) {
      top = std::min(top, way.at);
      bottom = std::max(bottom, way.at);
    }
    const std::size_t tracks = assign((top + bottom) / 2.0f);
    const auto lane = static_cast<float>(cell.x);
    const auto above = static_cast<float>(tracks);
    // Down by whole lines, so the boxes stay on them.
    const float needs =
        static_cast<float>(start.y) + (tracks == 0 ? 0.0f : (above + 1.0f) * lane) - top;
    const std::int32_t over =
        moved || needs <= 0.0f ? 0 : on_lines(static_cast<std::int32_t>(needs));
    for (std::size_t box = 0; box < _placed.size(); ++box)
      if (_joined[box])
        _placed[box].at.y += over;
    for (Way &way : _ways)
      way.at += static_cast<float>(over);
    top += static_cast<float>(over);
    bottom += static_cast<float>(over);
    lay_tracks(static_cast<std::int32_t>(top),
               static_cast<std::int32_t>(bottom),
               cell,
               moved ? (above + 1.0f) * lane : top - static_cast<float>(start.y));
    turns(boxes, cell);
    return static_cast<std::int32_t>(bottom) + (_below + 1) * static_cast<int>(cell.x);
  }

  // Each track's height: those above the boxes a lane apart, or closer where the room
  // above them is less, the first the farthest from them; those below a lane apart, the
  // first the nearest.
  void lay_tracks(std::int32_t top, std::int32_t bottom, glm::uvec2 cell, float room) {
    const auto lane = static_cast<float>(cell.x);
    float above = 0.0f;
    _below = 0;
    for (const Wire &wire : _wires)
      if (wire.tracked && wire.above)
        above = std::max(above, static_cast<float>(wire.track + 1));
      else if (wire.tracked)
        _below = std::max(_below, static_cast<std::int32_t>(wire.track + 1));
    const float step = std::min(lane, room / (above + 1.0f));
    for (const Wire &wire : _wires) {
      if (!wire.tracked)
        continue;
      const auto track = static_cast<float>(wire.track);
      const float at = wire.above
                           ? static_cast<float>(top) - (above - track + 0.5f) * step
                           : static_cast<float>(bottom) + (track + 1.0f) * lane;
      _lanes.push_back({.wire = wire.wire, .at = at});
    }
  }

  // A Wire a connection, tracked where a leg of it runs back.
  void gather(const Boxes &boxes, glm::uvec2 cell) {
    _wires.clear();
    for (std::size_t end = 0; end < _legs.size(); ++end) {
      const Leg &leg = _legs[end];
      if (leg.out <= leg.in)
        continue;
      const std::size_t wire = boxes.ends[end].wire;
      auto found = std::ranges::find(_wires, wire, &Wire::wire);
      if (found == _wires.end())
        found = _wires.insert(found,
                              {.wire = wire,
                               .from = leaves_at(boxes.ends[end], cell),
                               .tracked = true,
                               .first = leg.in,
                               .last = leg.out});
      found->first = std::min(found->first, leg.in);
      found->last = std::max(found->last, leg.out);
    }
  }

  // Each tracked connection in the channel nearer the height it leaves at, above the
  // columns or below them, the farther from the boxes the farther it leaves from them,
  // sharing a track with another whose span it does not meet. Returns how many tracks
  // lie above.
  std::size_t assign(float middle) {
    std::size_t tracks = 0;
    for (const bool above : {true, false}) {
      std::ranges::stable_sort(_wires, [&](const Wire &a, const Wire &b) {
        return above ? a.from < b.from : a.from > b.from;
      });
      for (std::size_t at = 0; at < _wires.size(); ++at) {
        Wire &wire = _wires[at];
        if (!wire.tracked || (wire.from < middle) != above)
          continue;
        wire.above = above;
        const auto before = _wires.begin() + static_cast<std::ptrdiff_t>(at);
        while (std::any_of(_wires.begin(), before, [&](const Wire &other) {
          return other.tracked && other.above == above && other.track == wire.track &&
                 other.first <= wire.last && wire.first <= other.last;
        }))
          ++wire.track;
        if (above)
          tracks = std::max(tracks, wire.track + 1);
      }
    }
    return tracks;
  }

  // Each connection's turns: in the gap before a column it passes, from the height it
  // comes at to its way past; in the gap before a reader, to the reader's; and running
  // back, in the gap after its writer to its track, and in the gap before its reader from
  // it. A connection turns in a gap in one lane, which its legs share, the lanes of each
  // gap in the order before gives.
  void turns(const Boxes &boxes, glm::uvec2 cell) {
    _turning.clear();
    for (const Way &way : _ways)
      if (const float from = comes_at(boxes, way.end, way.column, cell); from != way.at)
        turn(way.wire, way.column, {from, false}, {way.at, true});
    for (std::size_t end = 0; end < _legs.size(); ++end) {
      const Leg &leg = _legs[end];
      const std::size_t wire = boxes.ends[end].wire;
      const float to = arrives_at(boxes.ends[end], cell);
      if (leg.out <= leg.in) {
        if (const float from = comes_at(boxes, end, leg.in, cell); from != to)
          turn(wire, leg.in, {from, false}, {to, true});
        continue;
      }
      const float track = lane_at(wire, no_gap);
      turn(wire, leg.out, {leaves_at(boxes.ends[end], cell), false}, {track, false});
      turn(wire, leg.in, {track, true}, {to, true});
    }
    for (Turn &turned : _turning) {
      turned.left /= static_cast<float>(std::max(turned.lefts, 1u));
      turned.right /= static_cast<float>(std::max(turned.rights, 1u));
    }
    std::ranges::stable_sort(_turning, before);
    for (const Turn &turned : _turning)
      _lanes.push_back({.wire = turned.wire, .gap = turned.gap});
  }

  // A gap's lanes in the order that crosses them the fewest: first those whose turns all
  // lie at its left, as where a curve running back turns, the narrower nearer the column
  // before; then those reached from the left and left for the right, one turning up the
  // further left the higher it comes from, one turning down the further right; then those
  // whose turns all lie at its right, the wider first.
  static bool before(const Turn &a, const Turn &b) {
    if (a.gap != b.gap)
      return a.gap < b.gap;
    if (side(a) != side(b))
      return side(a) < side(b);
    const float a_span = a.high - a.low;
    const float b_span = b.high - b.low;
    if (side(a) != 1)
      return side(a) == 0 ? a_span < b_span : a_span > b_span;
    const bool a_up = a.right < a.left;
    if (a_up != (b.right < b.left))
      return a_up;
    return a_up ? a.left < b.left : a.left > b.left;
  }

  // A height a lane is reached at, and whether at its right.
  struct Side {
    float y = 0.0f;
    bool right = false;
  };

  // A connection's turn in a gap, from one height to another, joined to its lane there.
  void turn(std::size_t wire, std::size_t gap, Side from, Side to) {
    auto found = std::ranges::find_if(_turning, [&](const Turn &turned) {
      return turned.wire == wire && turned.gap == gap;
    });
    if (found == _turning.end())
      found = _turning.insert(found,
                              {.wire = wire, .gap = gap, .low = from.y, .high = from.y});
    for (const Side &at : {from, to}) {
      (at.right ? found->right : found->left) += at.y;
      ++(at.right ? found->rights : found->lefts);
      found->low = std::min(found->low, at.y);
      found->high = std::max(found->high, at.y);
    }
  }

  // Its turns all at its left, reached from the left and left for the right, or all at
  // its right.
  static int side(const Turn &turn) {
    return turn.rights == 0 ? 0 : turn.lefts == 0 ? 2 : 1;
  }

  // Each gap as wide as a column's gap and its lanes, or before the first column and
  // after the last, its lanes with a lane either side; each column's left, on the
  // ground's next line; and each lane in the middle of its gap, a lane apart, in the
  // order its turns came.
  void widen(std::size_t count, glm::uvec2 cell, glm::ivec2 start) {
    const auto lane = static_cast<std::int32_t>(cell.x);
    const auto base = [&](std::size_t gap, bool laned) {
      return gap == 0 || gap == count ? (laned ? lane : 0)
                                      : static_cast<std::int32_t>(column_gap * cell.x);
    };
    _ins.assign(count + 1, 0);
    for (const Lane &placed : _lanes)
      if (placed.gap != no_gap)
        ++_ins[placed.gap];
    _gaps.assign(count + 1, 0);
    for (std::size_t gap = 0; gap <= count; ++gap)
      _gaps[gap] = base(gap, _ins[gap] != 0) + _ins[gap] * lane;
    _lefts.assign(count, 0);
    for (std::size_t column = 0; column < count; ++column) {
      const std::int32_t left =
          column == 0 ? start.x : _lefts[column - 1] + _widths[column - 1];
      _lefts[column] = on_lines(left + _gaps[column]);
    }
    _ins.assign(count + 1, 0);
    for (Lane &placed : _lanes)
      if (placed.gap != no_gap) {
        const std::size_t gap = placed.gap;
        const std::int32_t left = gap == 0 ? start.x : _lefts[gap - 1] + _widths[gap - 1];
        // What the column after it moved right to start on a line widens the gap.
        const std::int32_t wider = gap < count ? _lefts[gap] - left - _gaps[gap] : 0;
        const std::int32_t middle = left + (base(gap, true) + wider) / 2;
        placed.at = static_cast<float>(middle + lane * _ins[gap]++) +
                    static_cast<float>(lane) / 2.0f;
      }
  }

  // The heights a curve leaves its writer at and reaches its reader at: its ports'.
  float leaves_at(const End &end, glm::uvec2 cell) const {
    return static_cast<float>(_placed[end.from].at.y) +
           row_in(end.from, end.from_row, cell);
  }
  float arrives_at(const End &end, glm::uvec2 cell) const {
    return static_cast<float>(_placed[end.to].at.y) + row_in(end.to, end.to_row, cell);
  }

  float lane_at(std::size_t wire, std::size_t gap) const {
    const auto found = std::ranges::find_if(
        _lanes, [&](const Lane &lane) { return lane.wire == wire && lane.gap == gap; });
    return found == _lanes.end() ? 0.0f : found->at;
  }

  // Each end's waypoints: from its writer's port, past each column between on its way
  // there, or along its track, to its reader's, turning in its lane of each gap.
  void route(const Boxes &boxes, glm::uvec2 cell) {
    _routes.assign(boxes.ends.size(), {});
    _waypoints.clear();
    for (std::size_t end = 0; end < boxes.ends.size(); ++end) {
      const std::size_t first = _waypoints.size();
      const End &ends = boxes.ends[end];
      const Leg &leg = _legs[end];
      const glm::vec2 from = port(ends.from, ends.from_row, true, cell);
      const glm::vec2 to = port(ends.to, ends.to_row, false, cell);
      float down = from.y;
      const auto turn_to = [&](std::size_t gap, float at) {
        if (at == down)
          return;
        const float across = lane_at(ends.wire, gap);
        add({across, down}, first);
        add({across, at}, first);
        down = at;
      };
      add(from, first);
      for (std::size_t column = leg.out; column < leg.in; ++column)
        turn_to(column, _ways[way_of(ends.wire, column)].at);
      if (leg.out > leg.in)
        turn_to(leg.out, lane_at(ends.wire, no_gap));
      turn_to(leg.in, to.y);
      add(to, first);
      _routes[end] = {.first = first, .count = _waypoints.size() - first};
    }
  }

  // The middle of a box's port row, at its left edge or its right.
  glm::vec2 port(std::size_t box, std::size_t row, bool right, glm::uvec2 cell) const {
    const Placed &placed = _placed[box];
    const float across = right ? static_cast<float>(placed.extent.x) : 0.0f;
    return glm::vec2(placed.at) + glm::vec2(across, row_in(box, row, cell));
  }

  // A waypoint after the route's last, merged with it where it adds no turn: the same
  // place, or on along the same straight line.
  void add(glm::vec2 point, std::size_t first) {
    const std::size_t count = _waypoints.size() - first;
    if (count > 0 && _waypoints.back() == point)
      return;
    if (count > 1) {
      const glm::vec2 one = _waypoints.back() - _waypoints[_waypoints.size() - 2];
      const glm::vec2 two = point - _waypoints.back();
      if ((one.y == 0.0f && two.y == 0.0f && (one.x > 0.0f) == (two.x > 0.0f)) ||
          (one.x == 0.0f && two.x == 0.0f && (one.y > 0.0f) == (two.y > 0.0f))) {
        _waypoints.back() = point;
        return;
      }
    }
    _waypoints.push_back(point);
  }

  std::vector<Placed> _placed;
  std::vector<Leg> _legs;        // by end
  std::vector<Walk> _walked;
  std::vector<Lane> _lanes;
  std::vector<Route> _routes;
  std::vector<glm::vec2> _waypoints;
  std::vector<bool> _joined; // by box, whether a curve ends at it, so it is in a column
  std::vector<Way> _ways;
  // What stands in the columns, by its box or after them its way, for Ranks to order.
  std::vector<Rung> _rungs;
  std::vector<std::size_t> _rung_of; // by box
  std::vector<Tie> _ties;
  Ranks _ranks;
  // Of a column, what stands in it, from where to where, and the ways past it.
  std::vector<glm::vec2> _stands;
  std::vector<std::size_t> _passing;
  Runs _runs;
  std::int32_t _below = 0; // tracks, under the columns
  // Each column's width and left, each gap's width and the lanes placed in it so far, and
  // the connections and turns there.
  std::vector<std::int32_t> _widths;
  std::vector<std::int32_t> _lefts;
  std::vector<std::int32_t> _gaps;
  std::vector<std::int32_t> _ins;
  // Where a person placed any, the boxes in columns, left to right, and by box, whether
  // it lies across the gap between two.
  std::vector<std::size_t> _sorted;
  std::vector<bool> _across;
  std::vector<std::size_t> _wrapped; // by box, the column it wraps into
  std::vector<Wire> _wires;
  std::vector<Turn> _turning;
};

} // namespace
