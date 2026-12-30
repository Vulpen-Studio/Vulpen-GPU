#pragma once

#include "Desk.h"
#include "Docks.h"
#include "Kept.h"
#include "Places.h"
#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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

// Each line on its own view, whichever view the line that ran the command addressed.
void send(Edit &edit, std::string_view line) {
  edit.call.commands().send(std::format("{}: {}", edit.desk.view_name, line));
}

// A dock hides neither half, at the ratio it kept, or at one given.
void show_both(Edit &edit,
               const std::string &split,
               std::optional<float> given = std::nullopt) {
  const VP::View &view = edit.view();
  const float kept = cut_written(view, split)->kept;
  const float ratio = given ? *given : edit.desk.kept_ratio(view, split);
  const bool hides = !held_param(view, split, hides_param).empty();
  if (hides)
    send(edit, std::format("param unset {} {}", split, hides_param));
  if (ratio != kept)
    send(edit, std::format("param set {} ratio {}", split, ratio));
}

// A param of its own holds the text, in the step of the line at hand; none unsets it.
// Nothing is sent where it holds that already.
void keep(Edit &edit, std::string_view param, const std::string &text) {
  if (text == held_param(edit.view(), edit.desk.docking, param))
    return;
  send(edit,
       text.empty() ? std::format("param unset {} {}", edit.desk.docking, param)
                    : std::format("param set {} {} {}", edit.desk.docking, param, text));
}

// A line leaves its params saying what is so still, and finds them so, whatever a
// person's hand did between: a show of another panel or a typed line gives some room
// back without a second maximize, and once no dock it hid a half of hides one, the
// maximize has ended; and a panel that shows, or is gone, needs no old place.
void keep_current(Edit &edit) {
  const VP::View &view = edit.view();
  const std::string holds =
      docks_named(edit.desk.docking, maximized_in(view, edit.desk.docking));
  const std::string seated =
      docks_named(edit.desk.docking, seated_in(view, edit.desk.docking));
  std::vector<OldPlace> places = places_in(view, edit.desk.docking);
  std::erase_if(places, [&](const OldPlace &old) {
    const std::string bar = old.panel + std::string(bar_node);
    return !seating_of(view, bar) || !hidden(view, bar);
  });
  keep(edit, maximized_param, holds);
  keep(edit, seated_param, seated);
  keep(edit, places_param, places_named(edit.desk.docking, places));
}

// The maximize ends, its docks and those seated in its room free of it.
void end_maximize(Edit &edit) {
  keep(edit, maximized_param, {});
  keep(edit, seated_param, {});
}

// Where each panel named that shows lies once every panel shows, kept as a line hides
// it, so a show gives it that room back (F-366). Along an axis a dock seated in the
// room a maximize holds shares, in that room as it is, as that maximize's end moves the
// place with the dock. Its own panels' alone: another desk's, hid by a line that came
// before that desk's docking joined the chain, as one with no picture yet, would leave a
// place here that no show reads and a restart drops.
void keep_places(Edit &edit, std::span<const std::string> panels) {
  const VP::View &view = edit.view();
  std::vector<OldPlace> places = places_in(view, edit.desk.docking);
  const auto shows = [&](std::string_view panel) {
    const std::string bar = std::string(panel) + std::string(bar_node);
    return edit.desk.owns(panel) && seating_of(view, bar) && !hidden(view, bar);
  };
  std::erase_if(places, [&](const OldPlace &old) {
    return std::ranges::find(panels, old.panel) != panels.end() && shows(old.panel);
  });
  for (const std::string &panel : panels)
    if (shows(panel)) {
      const std::string bar = panel + std::string(bar_node);
      places.push_back(
          {.panel = panel,
           .spans = {
               edit.desk.shown_place(view, bar, 0, edit.desk.held_along(view, bar, 0)),
               edit.desk.shown_place(view, bar, 1, edit.desk.held_along(view, bar, 1))}});
    }
  keep(edit, places_param, places_named(edit.desk.docking, places));
}

// A panel closed, moved, or new under a name one had, gets no place a hide kept for
// what was there, so a show gives it the room it has, as at its close, not an older
// one (F-366).
void forget_place(Edit &edit, std::string_view panel) {
  std::vector<OldPlace> places = places_in(edit.view(), edit.desk.docking);
  if (std::erase_if(places, [&](const OldPlace &old) { return old.panel == panel; }) > 0)
    keep(edit, places_param, places_named(edit.desk.docking, places));
}

// The name wanted, or with a number after it while a connection has it; a nested
// docking's named for the node it sits in too, as cli.graph-tabs inside ide.desks.cli,
// so the connections of two nodes' dockings never meet, as two desks'.
std::string free_name(Edit &edit, std::string_view wanted) {
  const VP::View &view = edit.view();
  const std::string base =
      edit.desk.nested() ? std::format("{}.{}", VP::short_name(edit.desk.parent), wanted)
                         : std::string(wanted);
  std::string name = base;
  for (std::size_t count = 2; named(view, name); ++count)
    name = std::format("{}-{}", base, count);
  return name;
}

// One named as a connection there is, from that one's port, adds its readers to those it
// has, so what a new node takes beside another is sent as those readers alone.
void connect(Edit &edit, const VP::Connection &connection) {
  std::string line =
      std::format("connect {} {}", connection.name, connection.from.text());
  for (const VP::Endpoint &to : connection.to)
    line += ' ' + to.reader_text();
  send(edit, line);
}

} // namespace
