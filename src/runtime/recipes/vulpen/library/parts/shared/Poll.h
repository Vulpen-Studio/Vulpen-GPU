#pragma once

#include "runtime/Operator.h"

#include <optional>

// When a part reads again what no port says changed, as git's marks, the files the
// graph relates and the folders of the tree: every two seconds while a person is there,
// and seldom once no input came for a minute, so a vulpen left alone costs the machine
// little, and its battery less, and what changed shows as the person comes back.
namespace {

// "Watch therefore, for ye know neither the day nor the hour wherein the Son of man
// cometh." Matthew 25:13

class Poll {
public:
  // Seconds from a reading's end to the next one's start: soon enough that what changed
  // shows while a person still looks, and with nobody there late by half a minute.
  static constexpr double while_there = 2.0;
  static constexpr double while_away = 30.0;
  // A person is there this long after the last input.
  static constexpr double there_for = 60.0;

  // The frame's input, heard at every cook, now in seconds of any one clock. The first
  // after a while away makes a reading due that ended two seconds before it or longer.
  void hear(const VP::InputPort &input, double now) {
    if (!_heard || !input.events().empty())
      _heard = now;
  }

  // A reading ended, so the next waits from now.
  void read(double now) {
    _read = now;
  }

  // Whether to read again now.
  bool due(double now) const {
    const bool there = _heard && now - *_heard < there_for;
    return !_read || now - *_read >= (there ? while_there : while_away);
  }

private:
  // When input came last, the first cook counting as some, as an edit or a launch is a
  // person's; and when a reading ended last, none before the first.
  std::optional<double> _heard;
  std::optional<double> _read;
};

} // namespace
