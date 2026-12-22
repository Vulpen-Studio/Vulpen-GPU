#pragma once

#include <string_view>

// The words the docking part and the desks part share about panels: how a panel's name
// says its kind, the docking's params the desks set and read, and the start of the lines
// the docking answers panel lines with that lay a panel beside another, which the desks
// keep to lay the desks out again. Both take them from here, so a rename in one is a
// rename in both (C02).
namespace {

// "Lift up your eyes on high, and behold who hath created these things, that bringeth out
// their host by number: he calleth them all by names by the greatness of his might, for
// that he is strong in power; not one faileth." Isaiah 40:26

// What ends a panel's name, after its kind, and a number for a second of the kind before
// it, as editor2-panel.
constexpr std::string_view panel_suffix = "-panel";
// The docking's params listing the kinds of panel a desk's lines can add, as tree, and
// those the desk holds: panel close leaves a kind out, nodes and all, and a hide never
// does.
constexpr std::string_view kinds_param = "kinds";
constexpr std::string_view panels_param = "panels";
// The copies the docking added, as it names them after each line that adds or takes one,
// and its desk as a run started anew brings them back with its own: named inside its
// node and joined by commas.
constexpr std::string_view copies_param = "copies";
// How a line of the docking's panel lines answer starts that lays a panel beside another.
constexpr std::string_view placing = "panel move ";

} // namespace
