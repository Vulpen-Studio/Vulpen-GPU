#pragma once

#include "contracts/Item.h"
#include "contracts/Palette.h"
#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Links.h"
#include "shared/Presented.h"
#include "Stateless.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only this part's files include this header, so what it holds stays in the unnamed
// namespace of the one file that builds the part: which terminal the graph is linked
// with, and the button that links it with the next (shared/Links.h).
namespace {

// "He that hath the bride is the bridegroom: but the friend of the bridegroom, which
// standeth and heareth him, rejoiceth greatly because of the bridegroom's voice: this my
// joy therefore is fulfilled." John 3:29

// The terminals of its desk a graph may be linked with, in the order the view lists them,
// which linking changes none of, so the button goes round them all. Not one linked with
// the graph that gives its place, another than this, as a press here takes no link from
// there.
std::vector<std::string> link_terminals(const VP::View &view, std::string_view graph) {
  std::vector<std::string> terminals;
  const std::string_view project = held_param(view, graph, project_param);
  for (const VP::Node &node : view.nodes) {
    if (node.recipe != terminal_recipe ||
        held_param(view, node.name, project_param) != project)
      continue;
    const VP::Connection *const place = connection_into(view, node.name, place_port);
    if (place && (place->from.node == graph ||
                  held_param(view, place->from.node, linked_param) != tab_key(node.name)))
      terminals.push_back(node.name);
  }
  return terminals;
}

// The terminal a graph is linked with, as its linked param names it, of those its place
// reaches; empty for none.
std::string linked_terminal(const VP::View &view,
                            std::string_view graph,
                            std::string_view named,
                            std::span<const std::string> terminals) {
  for (const std::string &terminal : terminals)
    if (const VP::Connection *const place = connection_into(view, terminal, place_port);
        tab_key(terminal) == named && place && place->from.node == graph)
      return terminal;
  return {};
}

// The button at the right of the graph's tab: link while it is linked with none, whose
// press links it with the first of the terminals, and lit, the terminal's name, whose
// press links it with the next, and after the last with none; so each press is the line
// that does it.
VP_VIEW::Item link_button(std::span<const std::string> terminals,
                          std::string_view linked,
                          std::string_view view,
                          std::string_view graph) {
  const auto now = std::ranges::find(terminals, linked);
  const bool lit = now != terminals.end();
  const auto next = lit ? now + 1 : terminals.begin();
  std::string label =
      lit ? std::format("{} {}", linked_mark, said_node(*now)) : std::string("link");
  const std::size_t bytes = lit ? label.size() : 0;
  return {.label = std::move(label),
          .command = next != terminals.end()
                         ? std::format("{}: cli link {} {}", view, *next, graph)
                         : std::format("{}: cli unlink {}", view, graph),
          .role = lit ? VP_VIEW::role("accent") : VP_VIEW::role("muted"),
          .end = true,
          .lit = bytes};
}

} // namespace
