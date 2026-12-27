#pragma once

#include "runtime/Operator.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the log as a person saw it, which
// Claude reads.
namespace {

// "And he that saw it bare record, and his record is true: and he knoweth that he saith
// true, that ye might believe." John 19:35

constexpr std::size_t log_room = 300; // log lines kept for the agent's log tool (A03)

// The log as a person saw it, but the agent's own lines: what the log tool reads, the
// newest of it each turn takes along, and the refusal of a line Claude ran, which comes
// as an error after it. A ring whose strings keep their room, so a line kept allocates
// nothing once it is full (CPP10).
class Seen {
public:
  // The lines of a frame, but those that start as the agent's own do.
  void keep(std::span<const VP::Logged> lines, std::string_view own) {
    for (const VP::Logged &line : lines) {
      if (line.text.starts_with(own))
        continue;
      VP::Logged &slot =
          _log.size() < log_room ? _log.emplace_back() : _log[_logged % log_room];
      slot.level = line.level;
      slot.text.assign(line.text);
      ++_logged;
    }
  }

  // How many lines it kept since the run began, which an error after names a line by.
  std::size_t count() const {
    return _logged;
  }

  // The newest lines it holds, at most so many, a line each.
  std::string newest(std::size_t most) const {
    std::string text;
    for (std::size_t at = _logged - std::min(_log.size(), most); at < _logged; ++at)
      text.append(kept(at).text).append("\n");
    return text;
  }

  // The first error kept since the count was so, while the ring still holds it; empty
  // for none.
  std::string error_since(std::size_t count) const {
    for (std::size_t at = std::max(count, _logged - _log.size()); at < _logged; ++at)
      if (kept(at).level == VP::Level::error)
        return kept(at).text;
    return {};
  }

private:
  const VP::Logged &kept(std::size_t at) const {
    return _log[at % log_room];
  }

  std::vector<VP::Logged> _log; // a ring of log_room once full
  std::size_t _logged = 0;
};

} // namespace
