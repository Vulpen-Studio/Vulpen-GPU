#include "shared/Poll.h"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>
#include <vector>

// The library's shared/Poll.h: when a part reads again what no port says changed, by the
// input it hears, each row a part's cooks a second apart from its first.

namespace VP::bench {

namespace {

// The seconds a part read at, cooking once a second for so long, with input at those
// named, each reading taking a second.
std::string read_at(int seconds, const std::vector<int> &input_at) {
  ::Poll poll;
  std::string read;
  bool reading = false;
  for (int now = 0; now <= seconds; ++now) {
    FakeInput input;
    if (std::ranges::find(input_at, now) != input_at.end())
      input.given.push_back({.kind = Event::Kind::pointer, .at = {1.0f, 2.0f}});
    poll.hear(input, now);
    if (std::exchange(reading, false)) {
      poll.read(now);
    } else if (poll.due(now)) {
      read.append(std::format("{}{}", read.empty() ? "" : " ", now));
      reading = true;
    }
  }
  return read;
}

} // namespace

void cases(Bench &bench) {
  bench.check("Poll.h/Poll::hear", [](Rows &rows) {
    rows.row(std::format("no input: {}", read_at(200, {})));
    rows.row(std::format("input at 100 s: {}", read_at(200, {100})));
    rows.row(std::format("input as a reading ended at 89 s: {}", read_at(130, {89})));
  });
  bench.check("Poll.h/Poll::due", [](Rows &rows) {
    ::Poll poll;
    rows.row(std::format("before any reading: {}", poll.due(5.0)));
    poll.read(5.0);
    rows.row(std::format("2 s after one, no input heard: {}", poll.due(7.0)));
    rows.row(std::format("30 s after it: {}", poll.due(35.0)));
  });
  bench.check("Poll.h/Poll::read", [](Rows &rows) {
    ::Poll poll;
    poll.hear(FakeInput(), 0.0);
    poll.read(1.0);
    for (const double now : {1.0, 2.5, 3.0})
      rows.row(std::format("read at 1 s, due at {} s: {}", now, poll.due(now)));
  });
}

} // namespace VP::bench
