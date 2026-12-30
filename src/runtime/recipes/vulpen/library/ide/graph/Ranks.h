#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

// Only Layout.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part: which stands over which in each column of the graph,
// and how far down, so its curves cross the least and run as level as they can.
namespace {

// "But every man in his own order: Christ the firstfruits; afterward they that are
// Christ's at his coming." 1 Corinthians 15:23

// One of a column: a box, or, a lane tall, the way a connection takes past it.
struct Rung {
  std::size_t column = 0;
  float height = 0.0f;
  bool way = false;
  std::size_t place = 0; // in its column, from its top
  std::size_t under = 0; // how many boxes of its column stand over it
  float at = 0.0f;       // its top
};

// What joins two of neighbouring columns, how far down each from its top.
struct Tie {
  std::size_t left = 0;
  float leaves = 0.0f;
  std::size_t right = 0;
  float reaches = 0.0f;
};

// Heights that each want to be somewhere and may not come before the one added before, so
// the nearest they all can be: those that would are one run, at the mean of its wants.
class Runs {
public:
  void clear() {
    _runs.clear();
  }

  void add(float at, float weight) {
    _runs.push_back({.weight = weight, .at = at, .count = 1});
    while (_runs.size() > 1 && _runs[_runs.size() - 2].at > _runs.back().at) {
      const Run last = _runs.back();
      _runs.pop_back();
      Run &run = _runs.back();
      run.at = (run.at * run.weight + last.at * last.weight) / (run.weight + last.weight);
      run.weight += last.weight;
      run.count += last.count;
    }
  }

  // Each as it was added, by its number, and where it is.
  template <class Each> void each(const Each &each) const {
    std::size_t at = 0;
    for (const Run &run : _runs)
      for (std::size_t nth = 0; nth < run.count; ++nth)
        each(at++, run.at);
  }

private:
  struct Run {
    float weight = 0.0f;
    float at = 0.0f;
    std::size_t count = 0;
  };
  std::vector<Run> _runs;
};

// Orders each column's rungs and sets their heights, by the ties between the columns: a
// rung goes to the mean of what it is tied to, a column at a time, from the left and from
// the right in turn, the order that crossed the fewest ties kept; then as near the mean
// height of its ties as those over it and under it leave it room.
class Ranks {
public:
  // The rungs come in the order a column starts with. A box starts on a line, apart lines
  // from the box over it and a lane from a way past.
  void rank(std::span<Rung> rungs,
            std::span<const Tie> ties,
            std::size_t columns,
            float lane,
            float line) {
    _rungs = rungs;
    _ties = ties;
    _lane = lane;
    _line = line;
    file(columns);
    order(columns);
    heights(columns);
  }

private:
  static constexpr int order_rounds = 12;
  static constexpr int height_rounds = 8;
  // How much harder a tie between two boxes pulls them level than one to a way does.
  static constexpr float box_pull = 4.0f;

  // Each column's rungs, one column after the other, and each rung's ties to the column
  // before it and to the one after.
  void file(std::size_t columns) {
    _starts.assign(columns + 1, 0);
    for (const Rung &rung : _rungs)
      ++_starts[rung.column + 1];
    for (std::size_t column = 0; column < columns; ++column)
      _starts[column + 1] += _starts[column];
    _filed.resize(_rungs.size());
    _next.assign(_starts.begin(), _starts.end());
    for (std::size_t rung = 0; rung < _rungs.size(); ++rung) {
      const std::size_t column = _rungs[rung].column;
      _rungs[rung].place = _next[column] - _starts[column];
      _filed[_next[column]++] = rung;
    }
    _by_right.resize(_ties.size());
    for (std::size_t tie = 0; tie < _ties.size(); ++tie)
      _by_right[tie] = tie;
    _by_left = _by_right;
    std::ranges::stable_sort(
        _by_right, {}, [&](std::size_t t) { return _ties[t].right; });
    std::ranges::stable_sort(_by_left, {}, [&](std::size_t t) { return _ties[t].left; });
  }

  std::span<std::size_t> column_of(std::size_t column) {
    return std::span(_filed).subspan(_starts[column],
                                     _starts[column + 1] - _starts[column]);
  }

  // A rung's ties, to the column before it or after it.
  std::span<const std::size_t> tied(std::size_t rung, bool before) const {
    const std::vector<std::size_t> &sorted = before ? _by_right : _by_left;
    const auto end_of = [&](std::size_t tie) {
      return before ? _ties[tie].right : _ties[tie].left;
    };
    const auto found = std::ranges::equal_range(sorted, rung, {}, end_of);
    return {found.begin(), found.end()};
  }

  // Where a tie ends in its column's order: at its rung, and how far down it.
  float ends(std::size_t rung, float down) const {
    return static_cast<float>(_rungs[rung].place) +
           (_rungs[rung].way ? 0.5f : down / (_rungs[rung].height + 1.0f));
  }
  float left_end(const Tie &tie) const {
    return ends(tie.left, tie.leaves);
  }
  float right_end(const Tie &tie) const {
    return ends(tie.right, tie.reaches);
  }

  void order(std::size_t columns) {
    std::size_t fewest = std::numeric_limits<std::size_t>::max();
    for (int round = 0; round < order_rounds && fewest != 0; ++round) {
      const bool before = round % 2 == 0;
      for (std::size_t step = 1; step < columns; ++step)
        sort(before ? step : columns - 1 - step, before);
      const std::size_t crossed = crossings();
      if (crossed < fewest) {
        fewest = crossed;
        _best = _filed;
      }
    }
    if (_best.size() == _filed.size() && columns > 1)
      _filed = _best;
    for (std::size_t column = 0; column < columns; ++column)
      number(column);
    _best.clear();
  }

  void number(std::size_t column) {
    std::size_t place = 0;
    for (const std::size_t rung : column_of(column))
      _rungs[rung].place = place++;
  }

  // A column by the mean of what its rungs are tied to on one side; one tied to nothing
  // there keeps its place.
  void sort(std::size_t column, bool before) {
    _keys.assign(_rungs.size(), 0.0f);
    for (const std::size_t rung : column_of(column)) {
      const std::span<const std::size_t> ties = tied(rung, before);
      float sum = 0.0f;
      for (const std::size_t tie : ties)
        sum += before ? left_end(_ties[tie]) : right_end(_ties[tie]);
      _keys[rung] = ties.empty() ? static_cast<float>(_rungs[rung].place)
                                 : sum / static_cast<float>(ties.size());
    }
    std::ranges::stable_sort(
        column_of(column), {}, [&](std::size_t rung) { return _keys[rung]; });
    number(column);
  }

  // How often two ties of neighbouring columns cross.
  std::size_t crossings() {
    std::size_t crossed = 0;
    _crossing.clear();
    for (const Tie &tie : _ties)
      _crossing.push_back(
          {static_cast<float>(_rungs[tie.left].column), left_end(tie), right_end(tie)});
    std::ranges::sort(_crossing);
    for (std::size_t one = 0; one < _crossing.size(); ++one)
      for (std::size_t two = one + 1;
           two < _crossing.size() && _crossing[two].column == _crossing[one].column;
           ++two)
        crossed += _crossing[one].left < _crossing[two].left &&
                           _crossing[one].right > _crossing[two].right
                       ? 1
                       : 0;
    return crossed;
  }

  // The room a rung keeps from the one over it: a line between two boxes, else a lane.
  float apart(std::size_t over, std::size_t under) const {
    return _rungs[over].way || _rungs[under].way ? _lane : _line;
  }

  void heights(std::size_t columns) {
    for (std::size_t column = 0; column < columns; ++column) {
      float down = 0.0f;
      const std::span<const std::size_t> rungs = column_of(column);
      for (std::size_t at = 0; at < rungs.size(); ++at) {
        down += at == 0 ? 0.0f : apart(rungs[at - 1], rungs[at]);
        _rungs[rungs[at]].at = down;
        down += _rungs[rungs[at]].height;
      }
    }
    for (int round = 0; round < height_rounds; ++round) {
      const bool last = round + 1 == height_rounds;
      for (std::size_t step = 0; step < columns; ++step)
        level(round % 2 == 0 ? step : columns - 1 - step,
              last || round % 2 == 0,
              last || round % 2 != 0);
    }
    for (std::size_t column = 0; column < columns; ++column)
      settle(column);
  }

  // A column's rungs, each as near the height its ties on the sides asked would be level
  // at as the order leaves it: runs of rungs that would lie over each other move as one,
  // to the mean of where each would be.
  void level(std::size_t column, bool before, bool after) {
    const std::span<const std::size_t> rungs = column_of(column);
    _runs.clear();
    float down = 0.0f; // of a rung from the first's, as close as they may stand
    for (std::size_t at = 0; at < rungs.size(); ++at) {
      const std::size_t rung = rungs[at];
      down += at == 0 ? 0.0f : _rungs[rungs[at - 1]].height + apart(rungs[at - 1], rung);
      _wants.clear();
      float weight = 0.0f;
      for (const bool side : {true, false})
        if (side ? before : after)
          for (const std::size_t found : tied(rung, side)) {
            const Tie &tie = _ties[found];
            const float pull =
                _rungs[tie.left].way || _rungs[tie.right].way ? 1.0f : box_pull;
            _wants.emplace_back(side ? _rungs[tie.left].at + tie.leaves - tie.reaches
                                     : _rungs[tie.right].at + tie.reaches - tie.leaves,
                                pull);
            weight += pull;
          }
      const float wanted = _wants.empty() ? _rungs[rung].at : middle(weight);
      // One tied to nothing goes where the others leave it, but stays where it can.
      weight = std::max(weight, 0.01f);
      _runs.add(wanted - down, weight);
    }
    down = 0.0f;
    _runs.each([&](std::size_t at, float run) {
      down +=
          at == 0 ? 0.0f : _rungs[rungs[at - 1]].height + apart(rungs[at - 1], rungs[at]);
      _rungs[rungs[at]].at = run + down;
    });
  }

  // The height half of a rung's ties, by their pull, would have it at or over: level with
  // one of them, where a mean is level with none.
  float middle(float weight) {
    std::ranges::sort(_wants, {}, [](const auto &want) { return want.first; });
    float pulled = 0.0f;
    for (const auto &[at, pull] : _wants) {
      pulled += pull;
      if (pulled * 2.0f >= weight)
        return at;
    }
    return _wants.back().first;
  }

  // Each box to the nearest line under what is over it, and how many are over each rung.
  void settle(std::size_t column) {
    const std::span<const std::size_t> rungs = column_of(column);
    float least = std::numeric_limits<float>::lowest();
    std::size_t boxes = 0;
    for (std::size_t at = 0; at < rungs.size(); ++at) {
      Rung &rung = _rungs[rungs[at]];
      rung.under = boxes;
      boxes += rung.way ? 0 : 1;
      if (at != 0)
        least = _rungs[rungs[at - 1]].at + _rungs[rungs[at - 1]].height +
                apart(rungs[at - 1], rungs[at]);
      if (rung.way) {
        rung.at = std::max(rung.at, least);
        continue;
      }
      rung.at = std::round(rung.at / _line) * _line;
      if (rung.at < least)
        rung.at = std::ceil(least / _line) * _line;
    }
  }

  // Of ties between two columns, the ends of one.
  struct Crossing {
    float column = 0.0f;
    float left = 0.0f;
    float right = 0.0f;
    auto operator<=>(const Crossing &) const = default;
  };

  std::span<Rung> _rungs;
  std::span<const Tie> _ties;
  float _lane = 0.0f;
  float _line = 0.0f;
  // Kept from one layout to the next, so one allocates nothing once they grew (CPP10).
  std::vector<std::size_t> _filed; // the rungs, by column and by place
  std::vector<std::size_t> _starts;
  std::vector<std::size_t> _next;
  std::vector<std::size_t> _best;
  std::vector<std::size_t> _by_right; // the ties, by the rung each reaches
  std::vector<std::size_t> _by_left;  // and by the one each leaves
  std::vector<float> _keys;
  std::vector<Crossing> _crossing;
  std::vector<std::pair<float, float>> _wants; // of a rung, the heights and their pulls
  Runs _runs;
};

} // namespace
