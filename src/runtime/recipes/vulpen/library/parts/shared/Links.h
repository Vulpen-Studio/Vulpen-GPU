#pragma once

#include "runtime/Text.h"
#include "shared/Strip.h"

#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace {

// "Endeavouring to keep the unity of the Spirit in the bond of peace." Ephesians 4:3

// A graph and a terminal linked go together: the prompt of each of the terminal's tabs is
// the graph's place, so cd typed there moves the graph, and the graph going anywhere
// moves the prompt. The place is one, the graph's, so neither follows the other and they
// never part. What says so is one too, the graph's linked param, so a graph has one
// terminal at most, and a terminal one graph, as its place comes from one: a link to a
// terminal that place does not reach is none.

// The param of a graph naming the terminal linked with it, by its key, as
// terminal2.command-line, so a desk kept under another name keeps it.
constexpr std::string_view linked_param = "linked";
// What a terminal and a graph linked each show before the other's name.
constexpr std::string_view linked_mark = "<>";

// A terminal or a graph as a person reads it, by its node, as its own tab names a copy:
// terminal 2 for ide.desks.cli.terminal2.command-line.
inline std::string said_node(std::string_view node) {
  const std::string_view key = tab_key(node);
  const std::string_view content = key.substr(0, key.find('.'));
  const std::size_t named = content.find_last_not_of("0123456789") + 1;
  return named == 0 || named == content.size()
             ? std::string(content)
             : std::format("{} {}", content.substr(0, named), content.substr(named));
}

// The terminal that runs a graph's lines, of a view's: the one linked with it, else the
// first its place reaches; null for none.
template <class Terminals>
typename Terminals::value_type terminal_paired(const Terminals &terminals,
                                               std::string_view graph) {
  typename Terminals::value_type first = nullptr;
  for (const auto terminal : terminals)
    if (terminal->graph() == graph) {
      if (terminal->linked())
        return terminal;
      if (!first)
        first = terminal;
    }
  return first;
}

} // namespace
