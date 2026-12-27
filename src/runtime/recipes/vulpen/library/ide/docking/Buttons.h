#pragma once

#include "contracts/Graphs.h"
#include "contracts/Item.h"
#include "contracts/Terminals.h"
#include "Desk.h"
#include "Docks.h"
#include "Places.h"
#include "runtime/View.h"
#include "shared/Panels.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, as Desk.h, so what it holds stays in the unnamed
// namespace of the one file that builds the part.
namespace {

// "And I say unto you, Ask, and it shall be given you; seek, and ye shall find; knock,
// and it shall be opened unto you." Luke 11:9

// What lists the panels of a kind the desk shown holds several of, as the menubar's
// button for them sends it.
constexpr std::string_view list_usage = "panel list";

// A kind of panel and the buttons of those of it, as the menubar shows them.
using Kinds = std::vector<std::pair<std::string, VP_VIEW::Items>>;

// The menubar's buttons for a desk's panels, written as its docks lay them out, and what
// the list of a kind's panels names them by (List.h).
class Buttons {
public:
  const VP_VIEW::Items &items() const {
    return _items;
  }

  // A button a kind of panel, in the order its kinds param names them, lit while one of
  // them shows, only as they change, so a frame allocates nothing for them (CPP10). One
  // panel of a kind is its own button; several are one named for their kind alone, as
  // terminal, whose press lists them (panel list), each by where it is, and a second
  // press shuts them. The last of the dockings hands on those of the one whose panels
  // show, which its cook finds.
  void write(const Desk &desk, const VP::View &view, std::span<const std::string> named) {
    Kinds kinds = kinds_of(desk, view, named);
    VP_VIEW::Items buttons;
    _listed.clear();
    _held_by.clear();
    for (const Seated &seated : desk.laid_out)
      if (const std::optional<Content> held = content_of(view, seated.panel))
        _held_by.emplace(seated.panel, held->tabs.node);
    for (auto &[kind, panels] : kinds) {
      if (panels.size() == 1) {
        // A copy alone, as graph2 once the first went, is the kind's panel now: its
        // button names the kind, as a terminal's conversations still name theirs.
        if (panels.front().label.starts_with(kind))
          panels.front().label = kind;
        buttons.push_back(std::move(panels.front()));
        continue;
      }
      const std::string line = std::format("{} {}", list_usage, kind);
      buttons.push_back(
          {.label = kind,
           .command = line,
           .current = std::ranges::any_of(panels, &VP_VIEW::Item::current)});
      _listed.emplace_back(kind, std::move(panels));
    }
    if (buttons != _items)
      _items = std::move(buttons);
  }

  // A kind's panels, as its button's press lists them: a graph named for where it is as
  // it lists, as graph - probe, as its own tab names its place, which a cd moves while
  // its panel stays; a terminal, and any other, as its button reads.
  VP_VIEW::Items listed(const Desk &desk, std::string_view kind) const {
    const auto found = std::ranges::find(_listed, kind, &Kinds::value_type::first);
    if (found == _listed.end())
      return {};
    VP_VIEW::Items items = found->second;
    for (VP_VIEW::Item &item : items) {
      const std::string_view panel =
          std::string_view(item.command).substr(item.command.rfind(' ') + 1);
      if (const std::string where = where_of(desk, panel);
          !where.empty() && item.label.starts_with(kind))
        item.label = std::format("{} - {}", kind, where);
    }
    return items;
  }

private:
  // Its panels' buttons by kind, and a button each kind its desk left out, which adds
  // it back, in the order its kinds param names them.
  static Kinds
  kinds_of(const Desk &desk, const VP::View &view, std::span<const std::string> named) {
    Kinds kinds;
    for (const Seated &seated : desk.laid_out) {
      if (seated.bare)
        continue;
      const std::string_view kind = kind_of(seated.panel);
      auto group = std::ranges::find(kinds, kind, &Kinds::value_type::first);
      if (group == kinds.end())
        group = kinds.insert(kinds.end(), {std::string(kind), {}});
      group->second.push_back(button_of(desk, view, seated));
    }
    for (const std::string &kind : desk.every_kind)
      // A press runs its line as typed, in the view the desk shown is for, so the line
      // names the docking's own view, as send does.
      if (left_out(desk, kind))
        kinds.push_back({kind,
                         {{.label = kind,
                           .command = std::format(
                               "{}: {}", desk.view_name, desk.adding(named, kind))}}});
    std::ranges::stable_sort(kinds, {}, [&](const auto &group) {
      return std::ranges::find(desk.every_kind, group.first) - desk.every_kind.begin();
    });
    return kinds;
  }

  // A panel's button, lit while it shows, whose press hides it or brings it back. A
  // panel with no strip has none: it is what it holds, which shows and hides by its own,
  // as the desks by their tabs. A terminal holding conversations' tabs alone is named for
  // them, as ai #3, not as a terminal.
  static VP_VIEW::Item
  button_of(const Desk &desk, const VP::View &view, const Seated &seated) {
    std::string_view label = VP::short_name(seated.panel);
    if (label.ends_with(panel_suffix))
      label.remove_suffix(panel_suffix.size());
    const std::optional<Content> held = content_of(view, seated.panel);
    const VP_VIEW::Terminal *const terminal = held ? desk.terminal_in(*held) : nullptr;
    const std::vector<std::string> chats = terminal && holds_chats_alone(view, *terminal)
                                               ? chats_held(view, *terminal)
                                               : std::vector<std::string>();
    const bool shows = seated.area.extent.x != 0 && seated.area.extent.y != 0;
    return {.label = !chats.empty()
                         ? std::format(
                               "{}{}",
                               terminal->chat_line(
                                   VP::number_in<std::size_t>(chats.front()).value_or(0)),
                               chats.size() > 1 ? std::format(" +{}", chats.size() - 1)
                                                : std::string())
                         : std::string(label),
            .command = std::format("panel {} {}", shows ? "hide" : "show", seated.panel),
            .current = shows,
            .menu = closes(desk, seated) ? std::format("menu panel for {}", seated.panel)
                                         : std::string()};
  }

  // The last folder of the place a panel's graph shows; empty for none, as at the top of
  // the start view, which names no folder, and for a terminal, whose folder is its own.
  std::string where_of(const Desk &desk, std::string_view panel) const {
    const auto held = _held_by.find(panel);
    if (held == _held_by.end() || !desk.graphs)
      return {};
    const std::string_view node = held->second;
    for (const VP_VIEW::Graph *const graph : *desk.graphs)
      if (graph->name() == node) {
        std::filesystem::path folder(graph->place().folder);
        if (!folder.has_filename())
          folder = folder.parent_path();
        return folder.filename().generic_string();
      }
    return {};
  }

  // Whether panel close takes a panel, as its desk's lines add its kind, or a copy of
  // it; a right press on its button opens the menu of menu.ini's [panel] for it.
  static bool closes(const Desk &desk, const Seated &seated) {
    return desk.nested() &&
           std::ranges::any_of(desk.every_kind, [&](const std::string &kind) {
             return has_kind(seated.kind, kind);
           });
  }

  // Whether its kinds param lists a kind no panel seated holds, as its desk left it out.
  static bool left_out(const Desk &desk, std::string_view kind) {
    return std::ranges::find(desk.every_kind, kind) != desk.every_kind.end() &&
           std::ranges::none_of(desk.laid_out, [&](const Seated &seated) {
             return has_kind(seated.kind, kind);
           });
  }

  VP_VIEW::Items _items; // a panel each it seats, as the last hands them on
  // The buttons of each kind it seats several of, which panel list lists.
  Kinds _listed;
  // The node whose tabs each panel seated holds, by the panel, as its buttons were
  // written, so a list names a graph or a terminal by where it is.
  std::map<std::string, std::string, std::less<>> _held_by;
};

} // namespace
