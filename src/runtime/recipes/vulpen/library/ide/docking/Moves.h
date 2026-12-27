#pragma once

#include "Copies.h"
#include "Desk.h"
#include "Docks.h"
#include "Edit.h"
#include "Kept.h"
#include "Places.h"
#include "Room.h"
#include "Seating.h"
#include "Showing.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Paths.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, as Desk.h, so what it holds stays in the unnamed
// namespace of the one file that builds the part. What a panel move does, by what the
// panel holds: it goes whole, or the tab, the file, the pin or the view it shows goes
// alone, beside another panel or into one of its kind; and the lines that put a panel
// where it is.
namespace {

// "For in him we live, and move, and have our being; as certain also of your own poets
// have said, For we are also his offspring." Acts 17:28

// A tab of the panel's kind, as its plus adds one, showing, stacked with what it holds:
// a copy of the graph it shows; in a terminal a new
// conversation's, as its line starting one, ai /new, makes, never a second terminal, so
// a tab is in one place; in an editor a file with no name yet; each taking the keys;
// in an output panel empty pins, which graph pin fills.
void add_tab(Edit &edit, const std::string &panel) {
  const VP::View &view = edit.view();
  const std::optional<Content> shown = shown_content(view, panel);
  const VP_VIEW::Graph *const graph = shown ? edit.desk.graph_of(*shown) : nullptr;
  const VP_VIEW::Terminal *const terminal =
      shown ? edit.desk.terminal_in(*shown) : nullptr;
  const VP_VIEW::Editor *const editor = shown ? edit.desk.editor_of(*shown) : nullptr;
  const std::string pins = edit.desk.pins_of(view, panel);
  const std::string kept = pins.empty() ? edit.desk.deck_in(view, panel) : pins;
  if (graph) {
    split(edit, graph->name(), panel, middle);
  } else if (terminal && !terminal->new_chat_line().empty()) {
    // To the view its desk is for, where the conversation it starts belongs, once the
    // keys reach the terminal, which its tab comes to: a focus line moves them the frame
    // after.
    if (!edit.desk.typed || edit.desk.typed->focus == terminal->name()) {
      edit.call.commands().send(terminal->new_chat_line());
    } else {
      edit.later.fronting = Later::Fronting{.reader = terminal->name(),
                                            .from = edit.desk.typed->focus,
                                            .line = terminal->new_chat_line()};
      send(edit, std::format("focus {}", terminal->name()));
    }
  } else if (editor) {
    send(edit, std::format("tab new {}", editor->name()));
    send(edit, std::format("focus {}", editor->name()));
  } else if (!kept.empty()) {
    const std::string project(param_value(*view.node(kept), project_param));
    add_pins(edit, project, {}, panel, panel, middle);
  } else {
    throw std::runtime_error(std::format(
        "{} takes no new tab: a panel holding a graph, a terminal, an editor, a "
        "deck or pins takes one",
        panel));
  }
}

// A target is a panel a dock seats, which a panel goes beside or into, or a dock, which
// it goes beside, as it holds no tabs. Into a panel goes only what is of its kind, so
// no strip shows the tabs of two kinds, as a project's beside the graph's.
void check_target(Edit &edit,
                  const std::string &panel,
                  const std::string &target,
                  std::string_view side) {
  const VP::View &view = edit.view();
  const bool dock = dock_named(view, target);
  const bool empty = !dock && holds_nothing(view, target);
  if (!feeding(view, seat_of(view, target)) ||
      (!dock && !empty && !content_of(view, target)))
    throw std::runtime_error(
        std::format("{} moves beside or into another panel a dock seats, or beside a "
                    "dock, not {}; ls lists the nodes",
                    panel,
                    target));
  // Beside a hidden panel, or a dock a hide gives none, the seam would take a share of
  // no room, and that half get none as it shows (F-366); a dock holding no panel, as
  // one whose panels a close let go, has none to show.
  if (const std::string seat = seat_of(view, target);
      side != middle && hidden(view, seat)) {
    const std::string shows = first_panel(view, seat);
    throw std::runtime_error(
        shows.empty()
            ? std::format("{} holds no panel, so {} gets no room beside it: move it "
                          "beside a panel that shows",
                          target,
                          panel)
            : std::format("{} is hidden, so {} gets no room beside it: panel show {} "
                          "first",
                          target,
                          panel == target ? std::string_view("another panel") : panel,
                          shows));
  }
  if (side != middle || panel == target || empty)
    return;
  if (dock)
    throw std::runtime_error(std::format("{} is a dock, which holds no tabs: {} goes "
                                         "beside it, left, right, top or bottom",
                                         target,
                                         panel));
  // A manifest that reads not leaves each panel its name's kind, as start names it.
  const std::string kind = VP::joined(edit.desk.kinds_of(view, panel));
  const std::string into = VP::joined(edit.desk.kinds_of(view, target));
  if (!kind.empty() && kind != into)
    throw std::runtime_error(std::format("{} holds {} and {} holds {}, and a panel "
                                         "holds one kind: it goes beside, left, "
                                         "right, top or bottom, not into it",
                                         panel,
                                         kind,
                                         target,
                                         into));
}

// A panel dropped in another's middle merges into it, every tab it holds going there:
// a terminal a split added that holds conversations' tabs alone hands them to the
// terminal there, and pins a move added hand theirs to the pins there, and each goes, so
// a split folds back; any other content, a stack whole, joins the target's in a stack,
// under one strip of tabs. So does a terminal with a tab of its own, one cli new added
// too: a person typed there, and nobody asked to close it.
void merge(Edit &edit, const std::string &panel, const std::string &target) {
  const VP::View &view = edit.view();
  const std::optional<Content> held = content_of(view, panel);
  const std::optional<Content> there = content_of(view, target);
  if (!held || (!there && !holds_nothing(view, target)))
    throw std::runtime_error(
        std::format("{} holds nothing to merge into {}", panel, target));
  if (!there) {
    const Content going = *held;
    if (seating_of(view, panel + std::string(bar_node)))
      leave(edit, panel);
    send(edit, std::format("node remove keep {}", panel));
    return fill(edit, going, target);
  }
  // Into the terminal the panel shows, of a stack of several there.
  VP_VIEW::Terminal *const terminal = edit.desk.terminal_in(*held);
  const std::optional<Content> shown = shown_content(view, target);
  if (VP_VIEW::Terminal *const taking = shown ? edit.desk.terminal_in(*shown) : nullptr;
      terminal && taking && edit.desk.added(terminal->name()) &&
      holds_chats_alone(view, *terminal))
    return fold_terminal(edit, *terminal, *taking);
  if (const VP::Node *const pins = view.node(held->tabs.node);
      pins && pins->recipe == pins_recipe && edit.desk.owns(pins->name) &&
      !edit.desk.in_manifest(pins->name))
    if (const std::string into = edit.desk.pins_of(view, target); !into.empty()) {
      fold_pins(edit, pins->name, into);
      return;
    }
  const Content going = *held;
  if (seating_of(view, panel + std::string(bar_node)))
    leave(edit, panel);
  send(edit, std::format("node remove keep {}", panel));
  join(edit, going, target);
}

// The conversation's tab a terminal shows goes to a panel of its own beside the target,
// a terminal holding conversations' tabs alone, which shows it, as a press on its tab
// there would. The terminal it left lets the tab go, so a conversation has one tab,
// and the keys go with it where it had them. Each terminal is named in its chats param
// by a line, as the terminals move a tab when a conversation goes on in another desk.
void move_chat(Edit &edit,
               const VP_VIEW::Terminal &terminal,
               const std::string &panel,
               const std::string &target,
               std::string_view side) {
  // Copied first: each edit replaces the view, and binds the terminals anew.
  const std::size_t chat = terminal.shown();
  const std::string leaving = terminal.name();
  const std::string showing = chat_line_of(edit, terminal, chat);
  std::vector<std::string> rest = chats_held(edit.view(), terminal);
  std::erase(rest, std::to_string(chat));
  const bool typed_here = edit.desk.typed && edit.desk.typed->focus == leaving;
  const std::string took = add_terminal(edit, terminal, panel, target, side);
  send(edit, std::format("param set {} {} {}", took, on_param, chats_alone));
  send(edit, chats_line(leaving, rest));
  send(edit, chats_line(took, {std::to_string(chat)}));
  // As a press on the tab sends it, once the terminals bound anew hold their tabs as
  // these lines left them: sent now, it would reach the one the tab left, which still
  // held it.
  edit.later.showing = {.line = showing, .binds = edit.desk.binds};
  if (typed_here)
    send(edit, std::format("focus {}", took));
}

// The file the editor shows goes into a new editor, in a panel of its own beside the
// target; then it closes in the editor it left, so a file is open in one editor at a
// time. A file with changes stays, as closing it would drop them; so does one not on
// disk, as a tab new's with no name yet, which the new editor could not read: a tab of
// its own with no name yet opens there instead, as tab new opens one, once the new
// editor is bound, as it is none before.
void move_file(Edit &edit,
               VP_VIEW::Editor &editor,
               const std::string &panel,
               const std::string &target,
               std::string_view side) {
  const std::string file(editor.shown());
  if (editor.changed())
    throw std::runtime_error(
        std::format("{} has changes: write saves them before it moves", file));
  const std::string text = add_editor(edit, editor, panel, target, side);
  const std::filesystem::path path(file);
  if (!listed_file(edit.call.files(), path)) {
    edit.later.showing = {.line =
                              std::format("{}: tab new {}", edit.desk.view_name, text),
                          .binds = edit.desk.binds};
    return;
  }
  send(edit, std::format("param set {} file {}", text, VP::quoted(file)));
  send(edit, std::format("close {}", VP::quoted(file)));
}

// A content a stack holds in a half, as a desk, goes: the stack lets go of it, the
// other half taking its place, and it joins what the target's middle holds, or at an
// edge goes beside the target, in a panel of its own.
void move_held(Edit &edit,
               const Holder &holder,
               const std::string &target,
               std::string_view side) {
  check_target(edit, holder.panel, target, side);
  const auto &[stack, half] = holder.halves.front();
  const Content going = let_go(edit, stack, half);
  if (side != middle)
    seat_new(edit, going, holder.panel, target, side);
  else if (holds_nothing(edit.view(), target))
    fill(edit, going, target);
  else
    join(edit, going, target);
  order_docks(edit);
}

// The pin a pins node shows goes into pins of their own, in a new output panel beside
// the target, as a deck's view goes; they keep it in view as the ones it left did,
// drawn by previews of their own. The pins it left show the next they hold, or,
// holding none, give the switch's half back to the project, or, added by a move, go
// with their panel.
void move_pin(Edit &edit,
              const std::string &pins,
              const std::string &panel,
              const std::string &target,
              std::string_view side) {
  // Copied first: each edit replaces the view these point into.
  const VP::View &view = edit.view();
  const VP::Node &node = *view.node(pins);
  const std::string moved(param_value(node, shown_param));
  const std::string project(param_value(node, project_param));
  const std::string switcher(param_value(node, switch_param));
  std::vector<std::string> left = split_names(param_value(node, holds_param));
  std::erase(left, moved);
  const bool own = edit.desk.in_manifest(pins) != nullptr;
  add_pins(edit, project, moved, panel, target, side);
  if (left.empty() && !own) {
    remove_pins(edit, pins);
    return;
  }
  send(edit,
       left.empty()
           ? std::format("param unset {} {}", pins, holds_param)
           : std::format("param set {} {} {}", pins, holds_param, joined_names(left)));
  send(edit,
       left.empty() ? std::format("param unset {} {}", pins, shown_param)
                    : std::format("param set {} {} {}", pins, shown_param, left.front()));
  if (left.empty() && !switcher.empty())
    send(edit, std::format("param set {} {} {}", switcher, shown_param, project_half));
}

// The view a deck shows goes into a deck of its own, in a new panel beside the target,
// as a file an editor shows goes into another editor: the decks' holds and shown params
// follow, and the connection bringing the view's pane its room then comes from the deck
// holding it, so the pane, and what it holds, as a frame held still, stay. The new deck
// takes what the deck the view left takes, but its room, as the keys part's typed, and
// is named for the kind of the panel the view left, which it takes as its kind, so its
// panel is of that kind too.
void move_view(Edit &edit,
               const std::string &deck,
               const std::string &panel,
               const std::string &target,
               std::string_view side) {
  const VP::View &view = edit.view();
  const VP::View &top = *edit.call.view("");
  const auto hosts = [&](std::string_view name) {
    return std::ranges::any_of(
        projects(top, edit.desk.view_name),
        [&](const VP::Child &child) { return child.name == name; });
  };
  const VP::Node &node = *view.node(deck);
  // Copied first: each edit replaces the view these point into.
  const std::string moved = deck_shows(node, shown_by(view), hosts);
  if (moved.empty())
    throw std::runtime_error(std::format("{} shows no view to move", deck));
  std::vector<std::string> left = split_names(param_value(node, holds_param));
  std::erase(left, moved);
  const VP::Connection *const room = connection_from(view, deck, moved);
  const std::optional<VP::Connection> pane = room ? std::optional(*room) : std::nullopt;
  const std::string kind(kind_of(panel));
  const std::string into = free_node(view, std::format("{}.{}", parent_of(target), kind));
  std::vector<VP::Connection> grown;
  for (const VP::Connection &connection : view.connections) {
    VP::Connection more = connection;
    for (const VP::Endpoint &to : connection.to)
      if (to.node == deck && to.port != area_port)
        more.to.push_back({into, to.port});
    if (more.to.size() != connection.to.size())
      grown.push_back(std::move(more));
  }
  send(edit,
       std::format("node add {} recipe={} param={}={} param={}={} param={}={}",
                   into,
                   deck_recipe,
                   holds_param,
                   moved,
                   shown_param,
                   moved,
                   kind_param,
                   kind));
  send(edit, std::format("node move {} {}", into, edit.desk.docking));
  for (const VP::Connection &connection : grown) {
    send(edit, std::format("disconnect {}", connection.name));
    connect(edit, connection);
  }
  seat_new(
      edit,
      {.area = {{into, std::string(area_port)}}, .tabs = {into, std::string(tabs_port)}},
      panel,
      target,
      side);
  send(edit,
       left.empty()
           ? std::format("param unset {} {}", deck, holds_param)
           : std::format("param set {} {} {}", deck, holds_param, joined_names(left)));
  if (pane) {
    send(edit, std::format("disconnect {}", pane->name));
    connect(edit, {.name = pane->name, .from = {into, moved}, .to = pane->to});
  }
}

// At an edge, an output panel's pin or view goes, as a tab of its own, into a panel of
// its own beside the target; beside itself, one showing its project alone, or pins of
// their own their one pin, gets an empty output panel beside it, which graph pin fills.
// False for a move of the panel whole, as any other panel's.
bool move_output(Edit &edit,
                 const std::string &panel,
                 const std::string &target,
                 std::string_view side) {
  const VP::View &view = edit.view();
  if (side == middle)
    return false;
  const bool itself = panel == target;
  const std::string deck = edit.desk.deck_in(view, panel);
  if (const std::string pins = edit.desk.pinned_in(view, panel); !pins.empty()) {
    const VP::Node &node = *view.node(pins);
    if (itself && deck.empty() && split_names(param_value(node, holds_param)).size() < 2)
      add_pins(
          edit, std::string(param_value(node, project_param)), {}, panel, panel, side);
    else
      move_pin(edit, pins, panel, target, side);
    return true;
  }
  if (deck.empty())
    return false;
  if (edit.desk.held(view, *edit.call.view(""), deck).size() >= 2) {
    move_view(edit, deck, panel, target, side);
    return true;
  }
  if (!itself)
    return false;
  const std::string project(param_value(*view.node(deck), project_param));
  add_pins(edit, project, {}, panel, panel, side);
  return true;
}

// The panels are its own view's, whichever view the line addressed, and every edit
// names that view, in one group. Into another panel's middle a panel merges whole, and
// into its own it gets a new tab; at an edge, a panel holding one content moves whole,
// beside the target, a panel or a dock, and one holding several, as a stack, lets go of
// the one it shows, which goes into a panel of its own beside it. A node a panel holds,
// as a desk, moves as that panel, or out of the stack holding it, though it hides.
// Returns what it did, as its answer.
std::string move(Edit &edit) {
  std::string panel(edit.call.arguments()[0]);
  std::string target(edit.call.arguments()[1]);
  const std::string side(edit.call.arguments()[2]);
  if (side != middle && std::ranges::find(sides, side) == sides.end())
    throw std::runtime_error(
        std::format("side {}: left, right, top, bottom or middle of {}", side, target));
  // A target a panel holds, as a desk, is that panel; a dock inside it, as a desk's
  // outermost, stays a dock, beside which a drop at the desk's edge goes.
  if (const VP::View &view = edit.view(); !dock_named(view, target))
    if (const std::optional<Holder> held = holding(view, target))
      target = held->panel;
  // Only among its own, so no panel sits in another docking's tree, as one desk's in
  // another's, which a close of either would cut out of the middle.
  if (!edit.desk.owns(target))
    throw std::runtime_error(
        std::format("{} moves beside or into a panel {} seats, or beside one of its "
                    "docks, not {}; ls lists the nodes",
                    panel,
                    edit.desk.docking,
                    target));
  if (edit.call.arguments().size() > 3)
    edit.share = share_of(edit.call.arguments()[3], side);
  const std::string moved =
      side == middle    ? std::format("moved {} into {}", panel, target)
      : panel == target ? std::format("split {}, a new panel at its {}", panel, side)
                        : std::format("moved {} to the {} of {}", panel, side, target);
  // A node named beside the panel holding it is that node, whatever tab its panel
  // shows: a terminal so named gains one more, as cli new sends, where its panel so
  // named hands over the conversation's tab it shows.
  bool named = false;
  if (const std::optional<Holder> holder = holding(edit.view(), panel)) {
    if (side == middle && holder->panel == target)
      return std::format("{} is in {} already", panel, target);
    if (!holder->halves.empty()) {
      // Beside itself, as cli new sends, a terminal in a stack gains one more beside the
      // panel, as one alone in it does; any other leaves the stack.
      const VP_VIEW::Terminal *const more =
          edit.call.arguments()[0] == edit.call.arguments()[1]
              ? edit.desk.terminal_under(panel)
              : nullptr;
      if (more) {
        check_target(edit, holder->panel, target, side);
        split_terminal(edit, *more, holder->panel, side);
        order_docks(edit);
        return std::format("split {}, a new panel at its {}", holder->panel, side);
      }
      move_held(edit, *holder, target, side);
      return moved;
    }
    named = holder->panel == target;
    panel = holder->panel;
  }
  // Before a deck's view moves too, which seats a panel in the target's place.
  check_target(edit, panel, target, side);
  if (side == middle) {
    if (panel == target)
      add_tab(edit, panel);
    else
      merge(edit, panel, target);
    order_docks(edit);
    return panel == target ? std::format("added a tab to {}", panel) : moved;
  }
  if (move_output(edit, panel, target, side)) {
    order_docks(edit);
    return moved;
  }
  const VP::View &view = edit.view();
  const VP::View &top = *edit.call.view("");
  const VP::Connection *const into = feeding(view, panel + std::string(bar_node));
  const std::optional<Content> held = content_of(view, panel);
  const VP_VIEW::Graph *const graph = held ? edit.desk.graph_of(*held) : nullptr;
  // The one a stack of them shows, whose conversation's tab goes as any other's.
  const std::optional<Content> shown = shown_content(view, panel);
  const VP_VIEW::Terminal *const terminal =
      shown ? edit.desk.terminal_in(*shown) : nullptr;
  const bool alone = !edit.desk.several(view, top, panel);
  // A conversation's tab shown goes alone; but a terminal holding one alone, which it
  // would leave empty, moves whole.
  const bool chat_shown =
      !named && terminal && terminal->shown() > 0 &&
      !(holds_chats_alone(view, *terminal) && chats_held(view, *terminal).size() == 1);
  // A terminal alone in its panel with no conversation's tab to hand over gains one
  // more beside it, as a graph gains a copy.
  const bool more = terminal && panel == target && !chat_shown && alone;
  if (panel == target && !graph && !terminal && alone)
    throw std::runtime_error(std::format(
        "{} splits beside itself only holding several, the one it shows leaving it, "
        "holding a graph or a terminal, one more coming beside it, a terminal showing "
        "a conversation's tab, as ai #3, handing that over, or holding a deck or pins",
        panel));
  if (!into || !into->from.node.ends_with(split_node) || !held)
    throw std::runtime_error(
        std::format("{} is no panel a dock seats; ls lists the nodes", panel));
  if (VP_VIEW::Editor *const editor = edit.desk.editor_of(*held);
      editor && editor->count() > 1) {
    move_file(edit, *editor, panel, target, side);
  } else if (graph && panel == target) {
    split(edit, graph->name(), panel, side);
  } else if (chat_shown) {
    move_chat(edit, *terminal, panel, target, side);
  } else if (more) {
    split_terminal(edit, *terminal, panel, side);
  } else if (!stack_of(view, *held).empty()) {
    seat_new(edit, unstack(edit, panel), panel, target, side);
  } else {
    move_beside(edit, panel, target, side);
  }
  order_docks(edit);
  return moved;
}

// The lines that put what the panels beside a panel hold where it is now, from that
// panel holding it all, as the desks sit in theirs at a start: top-down, a dock's half
// not holding the one the panel keeps gets its first moved beside that one, with the
// half's share, then each half is laid out in its place, a panel's others joining its
// first. They name only what panels hold, as desks, never a panel or a dock, whose
// names a next start chooses anew, so hosted.log can keep them. A node a panel holds
// stands for that panel and is the one kept, as the start's desk once its seat went.
void lines(Edit &edit, const std::string &named) {
  const VP::View &view = edit.view();
  const std::optional<Holder> holder = holding(view, named);
  const std::string panel = holder ? holder->panel : named;
  const VP::Node *const own = view.node(panel);
  const VP::Endpoint start{panel + std::string(bar_node), std::string(area_port)};
  const VP::Connection *const root = edit.desk.room_of(view);
  if (!own || own->recipe != panel_recipe || !feeding(view, start.node) || !root)
    throw std::runtime_error(
        std::format("{} is no panel {} seats, nor a node one holds; ls lists the nodes",
                    named,
                    edit.desk.docking));
  std::vector<std::string> kept;
  if (holder)
    kept.push_back(named);
  else
    held_under(view, start, kept);
  std::vector<std::string> lines;
  for (const VP::Endpoint &top : root->to) {
    std::vector<std::string> held;
    held_under(view, top, held);
    if (held.empty())
      continue;
    edit.desk.lay_out(view, top, kept.empty() ? held.front() : kept.front(), true, lines);
    break;
  }
  if (lines.empty())
    return edit.call.reply(
        std::format("{} holds all that the panels {} seats hold: no line moves any",
                    panel,
                    edit.desk.docking));
  std::string text;
  for (const std::string &line : lines)
    text.append(text.empty() ? "" : "\n").append(line);
  edit.call.reply(text);
}

} // namespace
