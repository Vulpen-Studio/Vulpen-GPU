#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

// Only Agent.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the conversations held here, a
// line each in a file beside the mailboxes, each by its number, and the times a row says.
namespace {

// "And they said one to another, Did not our heart burn within us, while he talked with
// us by the way, and while he opened to us the scriptures?" Luke 24:32

std::int64_t seconds_now() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

// A conversation held here: its number, which stays its own, Claude Code's id for it,
// when its last answer ended, in seconds since the epoch, its turns, and the first line
// of the words that began it.
struct Conversation {
  std::size_t number = 0;
  std::string session;
  std::int64_t ended = 0;
  std::size_t turns = 0;
  std::string words;
};

// A whole word as a number; none for any other word.
template <class Number> std::optional<Number> number_of(std::string_view word) {
  Number number{};
  const auto [past, failed] =
      std::from_chars(word.data(), word.data() + word.size(), number);
  if (failed != std::errc() || past != word.data() + word.size())
    return std::nullopt;
  return number;
}

// The conversations file's lines, newest first, each its number, id, when, turns and
// words; a line that is none of them is passed over, as a hand may have edited the file.
std::vector<Conversation> conversations_in(std::string_view text) {
  std::vector<Conversation> held;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string_view line = text.substr(at, end - at);
    at = end + 1;
    std::array<std::string_view, 4> fields;
    std::size_t from = 0;
    for (std::string_view &field : fields) {
      const std::size_t start = std::min(from, line.size());
      field = line.substr(start, std::min(line.find(' ', start), line.size()) - start);
      from = start + field.size() + 1;
    }
    const auto number = number_of<std::size_t>(fields[0]);
    const auto ended = number_of<std::int64_t>(fields[2]);
    const auto turns = number_of<std::size_t>(fields[3]);
    if (!number || !ended || !turns || from > line.size())
      continue;
    held.push_back({.number = *number,
                    .session = std::string(fields[1]),
                    .ended = *ended,
                    .turns = *turns,
                    .words = std::string(line.substr(from))});
  }
  return held;
}

std::string text_of(std::span<const Conversation> held) {
  std::string text;
  for (const Conversation &each : held)
    text.append(std::format("{} {} {} {} {}\n",
                            each.number,
                            each.session,
                            each.ended,
                            each.turns,
                            each.words));
  return text;
}

// The time of day now, as the person's own clock shows it, so the rows say when each
// question was asked; in UTC, so named, where no time zone database is to be had.
std::string clock_now() {
  const auto now =
      std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
  try {
    return std::format("{:%H:%M:%S}",
                       std::chrono::zoned_time(std::chrono::current_zone(), now));
  } catch (const std::runtime_error &) {
    return std::format("{:%H:%M:%S} UTC", now);
  }
}

// How long ago a moment was, as a person says it.
std::string ago(std::int64_t moment) {
  using namespace std::chrono;
  const seconds past{seconds_now() - moment};
  if (past < minutes(1))
    return "just now";
  if (past < hours(1))
    return std::format("{} min ago", duration_cast<minutes>(past).count());
  if (past < days(1))
    return std::format("{} h ago", duration_cast<hours>(past).count());
  return std::format("{} days ago", duration_cast<days>(past).count());
}

} // namespace
