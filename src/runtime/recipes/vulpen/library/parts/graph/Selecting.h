#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"
#include "contracts/Rect.h"
#include "Boxes.h"
#include "Layout.h"
#include "Level.h"
#include "Sight.h"
#include "Stateless.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the lines that select boxes of a
// level, say which are selected and find one, and what a select box takes.
namespace {

// "For many are called, but few are chosen." Matthew 22:14

// As a line, so a press selects as a script or an agent does (V06); a box no line can
// name, as what lies outside, joins the selection after it, raised as select raises the
// others, for the eye alone, as no line reaches it.
void send_select(VP::CommandPort &commands,
                 Level &level,
                 std::span<const std::string> nodes) {
  std::string line = std::format("{}: select", level.shown());
  for (const std::string &node : nodes)
    if (nameable(node))
      line.append(" ").append(node);
  commands.send(line);
  for (const std::string &node : nodes)
    if (!nameable(node))
      level.join(node);
}

// Whether a line can name it among the boxes of a level: a node, a view its view hosts,
// or a box shown, as a file's or a folder's.
bool boxed(const VP::View &view, const Level &level, std::string_view name) {
  const auto &children = view.children;
  return std::ranges::find(view.nodes, name, &VP::Node::name) != view.nodes.end() ||
         std::ranges::find(children, name, &VP::Child::name) != children.end() ||
         std::ranges::any_of(level.boxes().boxes, [&](const Box &box) {
           return box.name == name && nameable(box.name);
         });
}

// The view the graph shows, the current one, as the terminals' lines go to it, so a line
// to any other is refused rather than acting where nobody looks.
std::string shown_view(VP::Call &call) {
  std::string shown(call.commands().current());
  if (call.view(shown) != &call.view())
    throw std::runtime_error(
        std::format("the graph shows {}, so its lines go there, as {}: select",
                    VP::view_said(shown),
                    shown));
  return shown;
}

// In place of what was selected, each once; a name no box, node or view has is refused,
// and the selection stays.
void select_named(VP::Call &call, Level &level) {
  const std::string shown = shown_view(call);
  std::vector<std::string> chosen;
  for (const std::string_view name : call.arguments()) {
    if (!boxed(call.view(), level, name))
      throw std::runtime_error(std::format(
          "no node, view it hosts or box the graph shows is named {}; ls lists the "
          "nodes",
          name));
    if (std::ranges::find(chosen, name) == chosen.end())
      chosen.emplace_back(name);
  }
  std::string named;
  for (const std::string &name : chosen)
    named.append(named.empty() ? "" : ", ").append(name);
  level.select(std::move(chosen), shown);
  call.reply(named.empty() ? "let go of the selection" : "selected " + named);
}

// As a line names each, a row each.
void tell_selected(VP::Call &call, const Level &level) {
  const std::string shown = shown_view(call);
  bool any = false;
  for (const std::string &name : level.selection(shown)) {
    const std::size_t at = level.find(name);
    if (at == no_box && !boxed(call.view(), level, name))
      continue;
    call.reply(at == no_box ? name : level.line_name(at));
    any = true;
  }
  if (!any)
    call.reply("nothing is selected");
}

// From the box after the one selected last, or the first, round to that one: the first
// whose name or a row holds the words is selected, as select does, so the next find goes
// on past it; the graph stays where it is, as the find bar's search only marks a box.
void find_box(VP::Call &call, Level &level) {
  std::string wanted;
  for (const std::string_view word : call.arguments())
    wanted.append(wanted.empty() ? "" : " ").append(word);
  const std::vector<Box> &boxes = level.boxes().boxes;
  std::size_t start = 0;
  for (const std::string &name : level.selection())
    if (const std::size_t at = level.find(name); at != no_box)
      start = at + 1;
  for (std::size_t step = 0; step < boxes.size(); ++step) {
    const std::size_t at = (start + step) % boxes.size();
    const std::span<const BoxRow> rows = level.rows(at);
    if (mentions(boxes[at].title, wanted) ||
        std::ranges::any_of(rows, [&](const BoxRow &row) {
          return mentions(row.text, wanted) || mentions(row.written, wanted);
        })) {
      send_select(call.commands(), level, std::span(&boxes[at].name, 1));
      call.reply(std::format("found {} in {}", wanted, boxes[at].name));
      return;
    }
  }
  call.reply(std::format("no box the graph shows holds {}", wanted));
}

// Each box the select box touches joins the selection, and each selected already leaves
// it, as shift with a press adds one or takes it out; the select box is cut at the area,
// as it shows, so only what shows of a box is touched.
std::optional<std::vector<std::string>>
swept(const Level &level, const Sight &sight, const VP_VIEW::Rect &over) {
  std::vector<std::string> chosen = level.chosen();
  bool touched_any = false;
  for (std::size_t at = 0; at < level.placed().size(); ++at) {
    const Box &touched = level.box(at);
    if (!touches(sight.box(at), over))
      continue;
    touched_any = true;
    if (level.selected(touched.name))
      std::erase(chosen, touched.name);
    else
      chosen.push_back(touched.name);
  }
  return touched_any ? std::optional(std::move(chosen)) : std::nullopt;
}

} // namespace
