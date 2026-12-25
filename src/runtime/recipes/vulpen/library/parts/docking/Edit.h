#pragma once

#include "Desk.h"
#include "runtime/Operator.h"
#include "runtime/View.h"

#include <cstdint>
#include <optional>
#include <string>

// Only Docking.cpp includes this header, as Desk.h, so what it holds stays in the unnamed
// namespace of the one file that builds the part.
namespace {

// "And he that sat upon the throne said, Behold, I make all things new. And he said unto
// me, Write: for these words are true and faithful." Revelation 21:5

// What a line leaves for the frames after it, which the docking takes there: each here as
// it waits for what no line has, a room with size, a bind or the keys.
struct Later {
  // A fit asked while no room had size, and the last line that asked for one, which its
  // lines answer.
  Fitting due;
  VP::Asked asked;
  // The line showing a conversation's tab moved, or opening a tab in an editor a split
  // added, which waits for the bind after the move, as the binds counted then; none for
  // none.
  struct Showing {
    std::string line;
    std::uint64_t binds = 0;
  };
  std::optional<Showing> showing;
  // The terminal panel focus or a plus gave the keys, the node in focus then, and the
  // line that goes to it once they reach it, as one showing its own tab or starting a
  // conversation in it, which goes to the terminal in focus; none for none.
  struct Fronting {
    std::string reader;
    std::string from;
    std::string line;
  };
  std::optional<Fronting> fronting;
};

// A line to the docks as it runs, which each of its edits takes: the desk it reads, what
// it leaves for later, the call it answers, and the share of the room a panel it moves
// beside another takes, where its last word gives one.
struct Edit {
  const Desk &desk;
  Later &later;
  VP::Call &call;
  std::optional<float> share{};

  // The docks' view as the line's edits so far left it: each edit replaces it.
  const VP::View &view() const {
    return *call.view(desk.view_name);
  }
};

} // namespace
