#pragma once

#include "contracts/Editors.h"
#include "contracts/Terminals.h"
#include "Desk.h"
#include "Docks.h"
#include "Places.h"
#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, as Desk.h, so what it holds stays in the unnamed
// namespace of the one file that builds the part.
namespace {

// "Either what woman having ten pieces of silver, if she lose one piece, doth not light a
// candle, and sweep the house, and seek diligently till she find it?" Luke 15:8

// What a desk's panels held when last seen, so what emptied since hides or goes, and a
// file opened shows its panel: each by a line, as a person's.
class Sweep {
public:
  // A rebuild may have changed what a deck holds, which the next sweep reads again.
  void rebuilt() {
    _swept = false;
  }

  // A panel whose content the docking part added, an editor or a deck, goes once that
  // content held a tab and holds none, as its last file closed or its last view closed or
  // left, by panel hide, which takes it: the last tab closed closes the panel; a deck
  // brought back holding none of the projects it held, as they came back not, goes too.
  // The manifest's own editor and deck hide so, while each is all its panel holds, the
  // deck once a preview beside it holds no file either, and not while pins there do. A
  // file an editor comes to show, opened rather than left by a close, shows its panel
  // again, as a person who opens a file looks at it. An editor's files are read each
  // frame, without allocating; a deck's views and a preview's file change only with an
  // edit, so they are read after a rebuild. Never while its own node goes, as with its
  // desk as its project closes, whose editor's files go to another desk: what it would
  // hide goes with it.
  void sweep(VP::Cook &frame, const Desk &desk) {
    const VP::View *const now = frame.view(desk.view_name);
    if (!desk.manifest || !now ||
        std::ranges::none_of(now->nodes,
                             [&](const VP::Node &n) { return n.name == desk.docking; }))
      return;
    if (desk.editors)
      for (const VP_VIEW::Editor *editor : *desk.editors) {
        if (!desk.owns(editor->name()))
          continue; // another desk's, which its own docking sweeps
        const std::size_t count = editor->count();
        const std::string_view shown = editor->shown();
        const auto had = _editors_seen.find(editor->name());
        const bool seen = had != _editors_seen.end();
        const bool emptied = seen && count == 0 && had->second.count > 0;
        const bool opened = seen && !shown.empty() && shown != had->second.shown &&
                            count >= had->second.count;
        if (!seen || had->second.count != count || had->second.shown != shown)
          _editors_seen[editor->name()] = {count, std::string(shown)};
        // A copy panel close took hands its files on as it goes, emptied with no panel
        // left to hide. Read again: a hide before it here edited the view, replacing
        // the one now points into.
        const VP::View *const current = frame.view(desk.view_name);
        if (emptied && current && current->node(parent_of(editor->name())) &&
            (editor != desk.editors->back() || alone(frame.view(), editor->name())))
          hide_holding(frame, desk, editor->name());
        else if (opened)
          frame.commands().send(
              std::format("{}: panel show {}", desk.view_name, editor->name()));
      }
    // A terminal holding conversations' tabs alone closes as its last tab goes, closed,
    // moved back or gone on in another desk, nothing of it being left to show, while
    // another terminal of its desk stays; the last shows its own tab again.
    if (desk.terminals)
      for (const VP_VIEW::Terminal *terminal : *desk.terminals) {
        if (!desk.owns(terminal->name()))
          continue;
        // Read again: a send above, for an editor or a terminal, replaced the view.
        const VP::View *const current = frame.view(desk.view_name);
        const bool holding = current && !terminal->chats_in(*current).empty();
        if (std::exchange(_terminals_seen[terminal->name()], holding) && !holding &&
            current && holds_chats_alone(*current, *terminal))
          frame.commands().send(
              desk.spare(*current, terminal->name(), terminals_port)
                  ? std::format("{}: panel close {}", desk.view_name, terminal->name())
                  : std::format("{}: param set {} {} {}",
                                desk.view_name,
                                terminal->name(),
                                on_param,
                                on_window));
      }
    if (!std::exchange(_swept, true)) {
      forget_gone(frame.view());
      fold_emptied(frame, desk);
      std::vector<std::string> emptied;
      std::vector<std::string> unpinned;
      std::vector<std::string> previewed;
      for (const VP::Node &node : frame.view().nodes) {
        if (!desk.owns(node.name))
          continue; // another docking's, as a desk's, which it sweeps
        // Pins of their own panel, which a move added, go once their last pin does; added
        // empty, as beside an output panel itself or by its plus, only once they held
        // one.
        if (node.recipe == pins_recipe && desk.not_written(node.name)) {
          const bool holding = !param_value(node, holds_param).empty();
          if (std::exchange(_pins_seen[node.name], holding) && !holding)
            unpinned.push_back(node.name);
        }
        if (node.recipe != deck_recipe)
          continue;
        const bool own = desk.in_manifest(node.name);
        const bool preview = own && previews(frame.view(), node.name);
        const bool holding =
            preview || !desk.held(frame.view(), *frame.view(""), node.name).empty();
        const DeckSeen was = std::exchange(_decks_seen[node.name], {holding, preview});
        if ((!holding && was.holding &&
             (!own || (alone(frame.view(), node.name) &&
                       pins_beside(frame.view(), node.name).empty()))) ||
            (!own && param_value(node, holds_param).empty()))
          emptied.push_back(node.name);
        else if (preview && !was.preview)
          previewed.push_back(node.name);
      }
      // Pins by their own name, as their tab's close mark names them: in a stack beside
      // the output's switch, as a plus adds them, they go alone, not the panel.
      for (const std::string &pins : unpinned)
        frame.commands().send(std::format("{}: panel hide {}", desk.view_name, pins));
      for (const std::string &deck : emptied)
        hide_holding(frame, desk, deck);
      for (const std::string &deck : previewed)
        frame.commands().send(std::format("{}: panel show {}", desk.view_name, deck));
    }
  }

private:
  // What a node held when last seen is forgotten once the node goes, so one a later line
  // adds under its name, as free_node gives the lowest free, starts unseen, not emptied.
  void forget_gone(const VP::View &view) {
    const auto gone = [&](const auto &seen) { return !view.node(seen.first); };
    std::erase_if(_pins_seen, gone);
    std::erase_if(_decks_seen, gone);
    std::erase_if(_terminals_seen, gone);
    std::erase_if(_editors_seen, gone);
  }

  // A stack one of whose halves holds nothing any more, as a desk's nodes went with its
  // project, folds: what the other half holds takes the stack's place, its room and its
  // tabs, as a stack in a stack's half does too. A half's room reaching only what went
  // is read as gone, so no fold names a node that went. One stack a sweep: a fold's lines
  // are written from the view as it is, and those of a second, as for two projects closed
  // in one frame, would name what the first's took, a stack in a stack's half being named
  // by both. The rebuild the first brings sweeps again, and the next folds then.
  static void fold_emptied(VP::Cook &frame, const Desk &desk) {
    const VP::View &view = frame.view();
    std::vector<std::string> lines;
    for (const VP::Node &node : view.nodes) {
      if (node.recipe != stack_recipe || !desk.owns(node.name))
        continue;
      std::array<std::optional<Content>, 2> held{half_of(view, node.name, 0),
                                                 half_of(view, node.name, 1)};
      for (std::optional<Content> &half : held)
        if (half && half->area.empty())
          half.reset();
      const VP::Connection *const room =
          feeding(view, node.name + std::string(switch_node));
      const VP::Connection *const tabs =
          connection_from(view, node.name + std::string(switch_tabs_node), tabs_port);
      if (held[0].has_value() == held[1].has_value() || !room || !tabs)
        continue;
      const Content &staying = held[0] ? *held[0] : *held[1];
      lines.push_back(std::format("node remove keep {}", node.name));
      std::string line = std::format("connect {} {}", room->name, room->from.text());
      for (const VP::Endpoint &to : staying.area)
        line += ' ' + to.reader_text();
      lines.push_back(std::move(line));
      line = std::format("connect {} {}", tabs->name, staying.tabs.text());
      for (const VP::Endpoint &to : tabs->to)
        line += ' ' + to.reader_text();
      lines.push_back(std::move(line));
      break;
    }
    for (const std::string &line : lines)
      frame.commands().send(std::format("{}: {}", desk.view_name, line));
  }

  // panel hide of the panel whose content holds the node.
  static void hide_holding(VP::Cook &frame, const Desk &desk, std::string_view node) {
    const auto holding = std::ranges::find_if(desk.laid_out, [&](const Seated &seated) {
      return holds(frame.view(), seated.panel, node);
    });
    if (holding != desk.laid_out.end())
      frame.commands().send(
          std::format("{}: panel hide {}", desk.view_name, holding->panel));
  }

  // How many files each editor held and the one it showed, by its text node, whether
  // each deck held a view or, beside the manifest's own, a preview a file, and whether
  // pins a move added held a pin, as last seen, so one that held some and holds none
  // goes, or hides, and a file opened shows.
  struct EditorSeen {
    std::size_t count = 0;
    std::string shown;
  };
  struct DeckSeen {
    bool holding = false;
    bool preview = false;
  };
  std::map<std::string, EditorSeen, std::less<>> _editors_seen;
  std::map<std::string, DeckSeen, std::less<>> _decks_seen;
  std::map<std::string, bool, std::less<>> _pins_seen;
  std::map<std::string, bool, std::less<>> _terminals_seen; // whether it held a chat
  bool _swept = false; // the decks, since the last rebuild
};

} // namespace
