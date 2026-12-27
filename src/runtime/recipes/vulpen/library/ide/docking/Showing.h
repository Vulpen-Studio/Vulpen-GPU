#pragma once

#include "Copies.h"
#include "Desk.h"
#include "Docks.h"
#include "Edit.h"
#include "Kept.h"
#include "Places.h"
#include "Room.h"
#include "Seating.h"
#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, as Desk.h, so what it holds stays in the unnamed
// namespace of the one file that builds the part. Which panels show: a line hides one,
// shows it, gives it the whole room or the keys, or closes it, its kind with it where it
// is the last.
namespace {

// "And without controversy great is the mystery of godliness: God was manifest in the
// flesh, justified in the Spirit, seen of angels, preached unto the Gentiles, believed on
// in the world, received up into glory." 1 Timothy 3:16

// The param naming the conversation a terminal's own tab talks in, which goes with it.
constexpr std::string_view own_param = "own";

// The panel it showed: the one holding a node named, as a file opened shows its editor;
// seated, one this line seated in a half that was empty.
std::string show_panel(Edit &edit, const std::string &panel, bool seated = false) {
  const VP::View &view = edit.view();
  std::vector<Seating> way; // from the panel up, read before a line changes the view
  for (std::optional<Seating> seating = seating_of(view, panel + std::string(bar_node));
       seating;
       seating = seating_of(view, seating->split))
    way.push_back(*seating);
  if (way.empty())
    if (const std::optional<Holder> holder = holder_named(edit.call, view, panel)) {
      for (const std::string &line : fronts(view, *holder))
        send(edit, line);
      return show_panel(edit, holder->panel);
    }
  if (way.empty() && edit.desk.unseated(view, panel) && find_place(edit, panel))
    return show_panel(edit, panel, true);
  // A close this frame, or the one before, left the panel standing till its desk's
  // next cook: its kind named again, it stays, and shows as any other (F-402).
  if (const std::string_view kind = kind_of(top_of(edit.desk.parent, panel));
      edit.desk.nested() && edit.desk.owns(panel) &&
      (way.empty() ? edit.desk.left_out(view, kind) : edit.desk.closed(view, kind))) {
    send(edit, edit.desk.adding(edit.desk.panels_named(view), kind));
    if (way.empty())
      return panel;
  }
  if (way.empty())
    throw std::runtime_error(edit.desk.unfound(view, panel));
  for (auto seating = way.begin(); seating != way.end(); ++seating) {
    if (!seating->gives_none(seating->half))
      continue;
    const bool above = std::any_of(
        seating + 1, way.end(), [](const Seating &up) { return up.gives_none(up.half); });
    const VP::View &now = edit.view();
    if (above)
      send(edit, edit.desk.hides_line(seating->split, 1 - seating->half));
    else if (seated ? seating == way.begin() : edit.desk.was_empty(now, *seating))
      show_both(edit, seating->split, edit.desk.back_ratio(now, *seating));
    else
      show_both(edit, seating->split);
  }
  return panel;
}

// Every dock above the panel gives its half room again, at the ratio it kept; but a
// dock that a dock above it hid gives the panel's half all of it, as what else it holds
// was hidden before. A node a panel holds shows that panel, each stack it is in showing
// the half holding it, so a part naming what it shows in finds it after a move took it
// into another panel. A line to this view, as open's naming where a file goes, finds it
// in the view as it runs too: a node inside a component, or one handing a port to a
// node a panel holds. A panel of a kind its desk left out, inside its node, comes back
// from the desk's lines, as its panels param naming the kind again adds it back, and
// shows. Then a panel given room again gets back the place it had as it hid: a divider
// dragged into it meanwhile gives it back, the panels in the way keeping their size, as
// push_room says; where the show fits, as below, each panel the fit reaches shows at
// least a cell where the room allows, the seams moved as little as that needs; a seam
// seated in the room a maximize held keeps its share of the room it gives back.
void show(Edit &edit, const std::string &panel) {
  keep_current(edit);
  const VP::View &view = edit.view();
  const std::vector<std::string> hid =
      hidden_in(view, edit.desk.outermost_of(view).split);
  Spots before = edit.desk.spots_of(view);
  const std::vector<HeldDock> docks = edit.desk.held_docks(view);
  const std::string shown = show_panel(edit, panel);
  rescale_held(edit, docks, edit.desk.maximize_holds(edit.view()), &before);
  // A show that gave no panel room again, of a panel with its cell, as each file the
  // editor opens sends, moves nothing, so a ratio typed small stays (F-366); one
  // naming a node a panel holds fits that panel (F-366).
  if (const VP::View &now = edit.view();
      !revealed_in(now, hid).empty() || !edit.desk.has_cell(now, shown))
    fit(edit, {shown}, hid, std::move(before));
  keep_current(edit);
}

// The next panel of the kind after the one in focus, else its first, which shows if it
// hid, and the node in it that reads the keys takes them: the one whose tabs its strip
// shows, else the first of the keys part's readers it holds, as a find bar's comes
// after the text it finds in. A focus line, so the keys part keeps one owner of where
// keys go.
void focus(Edit &edit, std::string_view word) {
  const VP::View &view = edit.view();
  // A kind, as F2's panel focus terminal, goes round a terminal's tabs; a panel or a
  // node named, as a press on a terminal's own tab names its command line, shows it.
  const bool by_kind = std::ranges::any_of(
      edit.desk.laid_out, [&](const Seated &seated) { return seated.kind == word; });
  const std::optional<Holder> holder =
      std::ranges::any_of(edit.desk.laid_out,
                          [&](const Seated &seated) {
                            return seated.panel == word || seated.kind == word;
                          })
          ? std::nullopt
          : holder_of(view, word);
  if (holder)
    word = holder->panel;
  std::vector<std::size_t> kind;
  std::vector<std::string> kinds;
  // By the kind it holds, as panel move tells kinds, not by its name: a layout kept
  // before split panels were named for their kind names one for its content, as
  // ide.output-bar-panel.
  for (std::size_t at = 0; at < edit.desk.laid_out.size(); ++at) {
    const std::string &named = edit.desk.laid_out[at].kind;
    if (edit.desk.laid_out[at].panel == word || named == word)
      kind.push_back(at);
    if (!named.empty() && std::ranges::find(kinds, named) == kinds.end())
      kinds.push_back(named);
  }
  // A kind added back is a step, as panel show's is: with none, an undo of a line
  // before it would meet nodes and connections no step holds, and be refused (F-379).
  if (kind.empty() ? edit.desk.left_out(view, word) : edit.desk.closed(view, word)) {
    const std::string line = edit.desk.adding(edit.desk.panels_named(view), word);
    send(edit, line);
    edit.call.reply(
        std::format("added the {} panel back, as {} does: panel focus {} gives it "
                    "the keys once it shows",
                    word,
                    line,
                    word));
    return;
  }
  edit.call.no_step(); // where a person looks, as a switch
  if (kind.empty())
    throw std::runtime_error(std::format(
        "no panel is a {}; the kinds seated are {}", word, VP::joined(kinds)));
  const std::optional<std::size_t> now = edit.desk.framed;
  const auto terminals_in = [&](const Seated &seated) {
    return by_kind && kind_of(seated.panel) == kind_of_chain(edit.desk.terminals);
  };
  // To the view current, whose desk the panel framed is in; a terminal's own tab by this
  // view's own line.
  const auto show_tab = [&](const std::string &line, const Seated &seated) {
    edit.call.commands().send(std::format("{}: {}",
                                          line.starts_with(focus_line)
                                              ? std::string_view(edit.desk.view_name)
                                              : edit.call.commands().current(),
                                          line));
    edit.call.reply(std::format("showed {}, in {}", line, seated.panel));
  };
  if (now && std::ranges::find(kind, *now) != kind.end() &&
      terminals_in(edit.desk.laid_out[*now]))
    if (const std::string line = edit.desk.tab_line(view, edit.desk.laid_out[*now].panel);
        !line.empty())
      return show_tab(line, edit.desk.laid_out[*now]);
  auto next = now ? std::ranges::find(kind, *now) : kind.end();
  next = next == kind.end() || ++next == kind.end() ? kind.begin() : next;
  const Seated &panel = edit.desk.laid_out[*next];
  // The strip's first tab, but where that is the own tab of the terminal it shows, which
  // the lines below bring to the front as they give it the keys.
  if (terminals_in(panel))
    if (const std::string line = edit.desk.tab_line(view, panel.panel, true);
        !line.empty() &&
        line != std::format("{} {}", focus_line, edit.desk.reader_of(view, panel.panel)))
      return show_tab(line, panel);
  // A node in a stack behind another comes to the front, as a press on its tab brings it.
  if (holder)
    for (const std::string &line : fronts(view, *holder))
      send(edit, line);
  const std::string reader = edit.desk.reader_of(edit.view(), panel.panel);
  if (reader.empty())
    throw std::runtime_error(
        std::format("{} holds nothing that reads the keys", panel.panel));
  if (panel.area.extent.x == 0 || panel.area.extent.y == 0)
    show(edit, panel.panel);
  send(edit, std::format("focus {}", reader));
  // type begin goes to the terminal in focus, which a focus line moves the frame after.
  if (kind_of(panel.panel) == kind_of_chain(edit.desk.terminals) &&
      begins(edit.call.commands())) {
    if (!edit.desk.typed || edit.desk.typed->focus == reader)
      send(edit, own_tab_line);
    else
      edit.later.fronting = Later::Fronting{.reader = reader,
                                            .from = edit.desk.typed->focus,
                                            .line = std::string(own_tab_line)};
  }
  edit.call.reply(std::format("focused {}, in {}", reader, panel.panel));
}

// Every dock above the panel hides its other half, each ratio kept, so panel show of
// another gives its room back; a maximize of another panel ends first, so what it hid
// comes back with this one's end. For a panel given all of the room already, or seated
// in the room a maximize holds, the docks that maximize hid a half of show both again,
// a seam seated in the room moving to its share of the room's place once every panel
// shows (F-366), or, where no maximize holds, as hides alone left the panel the room,
// every dock above it does, each panel then kept a cell as a show keeps it. A panel of
// a kind its desk let go, as panel close lets it go, comes back as show brings it, and
// a maximize once it shows gives it the room, as focus does the keys.
// A node a panel holds is that panel, its tab in front, as show has it; one whose tab
// was behind another gives no room back, as nobody saw it have the room.
void maximize(Edit &edit, const std::string &named) {
  keep_current(edit);
  std::string panel = named;
  std::vector<std::string> front;
  if (const VP::View &now = edit.view(); !seating_of(now, named + std::string(bar_node)))
    if (const std::optional<Holder> holder = holder_named(edit.call, now, named)) {
      front = fronts(now, *holder);
      panel = holder->panel;
    }
  for (const std::string &line : front)
    send(edit, line);
  const VP::View &view = edit.view();
  std::vector<Seating> way; // from the panel up, read before a line changes the view
  for (std::optional<Seating> seating = seating_of(view, panel + std::string(bar_node));
       seating;
       seating = seating_of(view, seating->split))
    way.push_back(*seating);
  if (const std::string_view kind = kind_of(top_of(edit.desk.parent, panel));
      edit.desk.nested() && edit.desk.owns(panel) &&
      (way.empty() ? edit.desk.left_out(view, kind) : edit.desk.closed(view, kind))) {
    const std::string line = edit.desk.adding(edit.desk.panels_named(view), kind);
    send(edit, line);
    return edit.call.reply(
        std::format("added the {} panel back, as {} does: panel maximize "
                    "{} gives it the room once it shows",
                    kind,
                    line,
                    panel));
  }
  if (way.empty())
    throw std::runtime_error(edit.desk.unfound(view, panel));
  const auto all = [](const Seating &seating) {
    return seating.gives_none(1 - seating.half);
  };
  const std::vector<HeldDock> docks = edit.desk.held_docks(view);
  std::vector<std::string> given = maximized_in(view, edit.desk.docking);
  // A panel that has all the desk, but for the docks seated in the room a maximize
  // holds while it held, which show it, gives the room back; in that room, by the docks
  // that maximize hid a half of, so one hidden before stays so.
  if (front.empty() && std::ranges::all_of(way, [&](const Seating &seating) {
        return all(seating) || (edit.desk.seated_held(view, seating.split) &&
                                !seating.gives_none(seating.half));
      })) {
    const bool room = edit.desk.held_room(view, panel + std::string(bar_node));
    const std::vector<std::string> hid =
        hidden_in(view, edit.desk.outermost_of(view).split);
    Spots before = edit.desk.spots_of(view);
    if (!room)
      std::ranges::transform(way, std::back_inserter(given), &Seating::split);
    for (const std::string &split : given)
      show_both(edit, split);
    rescale_held(edit, docks, false, &before);
    end_maximize(edit);
    fit(edit, {panel}, hid, std::move(before));
    keep_current(edit);
    return edit.call.reply(
        std::format("gave the other panels back the room {} took", panel));
  }
  std::vector<std::string> others;
  panels_in(view, edit.desk.outermost_of(view).split, others);
  std::erase(others, panel);
  keep_places(edit, others);
  const auto for_panel = [&](const std::string &split) {
    const auto on_way = std::ranges::find(way, split, &Seating::split);
    return on_way != way.end() && all(*on_way);
  };
  const bool another = !std::ranges::all_of(given, for_panel);
  if (another) {
    for (const std::string &split : given)
      if (std::ranges::find(way, split, &Seating::split) == way.end())
        show_both(edit, split);
    std::erase_if(given, [&](const std::string &split) { return !for_panel(split); });
    rescale_held(edit, docks, false, nullptr);
    keep(edit, seated_param, {});
  }
  for (const Seating &seating : way)
    if (!all(seating)) {
      given.push_back(seating.split);
      send(edit, edit.desk.hides_line(seating.split, 1 - seating.half));
    }
  keep(edit, maximized_param, docks_named(edit.desk.docking, given));
  if (!another)
    rescale_held(edit, docks, true, nullptr);
  edit.call.reply(std::format("maximized {}, the other panels given no room", panel));
}

// A terminal's own tab leaves its strip while conversations' tabs stay beside it, as
// its x takes it, the terminal holding their tabs alone; one talking in a conversation
// lets that one's tab go with it. Whether it went.
bool take_own_tab(Edit &edit, const VP::View &view, const std::string &node) {
  const VP_VIEW::Terminal *terminal = nullptr;
  if (edit.desk.terminals && edit.desk.owns(node))
    for (const VP_VIEW::Terminal *const each : *edit.desk.terminals)
      if (each->name() == node)
        terminal = each;
  if (!terminal || holds_chats_alone(view, *terminal))
    return false;
  std::vector<std::string> rest = chats_held(view, *terminal);
  const std::string own(terminal->own_in(view));
  const bool talks = std::erase(rest, own) > 0;
  if (rest.empty())
    return false;
  if (talks)
    send(edit, chats_line(node, rest));
  if (!own.empty())
    send(edit, std::format("param unset {} {}", node, own_param));
  send(edit, std::format("param set {} {} {}", node, on_param, chats_alone));
  edit.call.reply(
      std::format("took the own tab of {}: its conversations' tabs stay", node));
  return true;
}

// The dock seating the panel gives its half no room, or, when its other half shows
// nothing either, the dock's own dock gives the dock none, and so up, so nothing
// hidden keeps a seam. A panel holding an editor the docking part added, which holds
// no file, goes with it instead, and so does its button, as nothing in it is kept. A
// node a panel holds is a tab, as its x names it, and every tab is like the others: a
// graph or a terminal goes while another of its desk stays, alone where a stack holds
// it beside another tab, the stack leaving its panel the content beside it; the last
// hides its panel. Its desk keeps the kind, so what the panel holds lives on hidden,
// changes and all, its button showing it again, as in a restart or a replay of it
// (V08).
void hide_panel(Edit &edit, const std::string &panel) {
  const VP::View &view = edit.view();
  if (!seating_of(view, panel + std::string(bar_node))) {
    if (take_own_tab(edit, view, panel))
      return;
    const std::optional<Holder> holder = holder_named(edit.call, view, panel);
    if (holder && !holder->halves.empty() && remove_added(edit, view, panel))
      return;
    // A tab's x, which names its node and not its panel, takes it away while another
    // of its kind stays, so none pile up hidden; the panel's button, naming the panel,
    // hides it still.
    if (holder)
      if (const std::optional<Content> held = content_of(view, holder->panel);
          held && remove_held(edit, *held))
        return edit.call.reply(std::format(
            "closed {}: another of its kind stays, so its x takes it away", panel));
    if (holder)
      return hide_panel(edit, holder->panel);
  }
  if (const std::string deck = edit.desk.deck_in(view, panel);
      !deck.empty() && edit.desk.not_written(deck) &&
      edit.desk.held(view, *edit.call.view(""), deck).empty()) {
    remove_deck(edit, deck);
    return;
  }
  // An editor's copy holding no file goes, as it holds nothing to keep.
  if (const std::optional<Content> held = content_of(view, panel)) {
    VP_VIEW::Editor *const editor = edit.desk.editor_of(*held);
    if (editor && editor != edit.desk.editors->back() && editor->count() == 0) {
      remove_copy(edit, editor->name(), editors_port);
      return;
    }
  }
  std::vector<Seating> way; // from the panel up, read before a line changes the view
  for (std::optional<Seating> seating = seating_of(view, panel + std::string(bar_node));
       seating;
       seating = seating_of(view, seating->split))
    way.push_back(*seating);
  if (way.empty())
    throw std::runtime_error(std::format("{} is no panel a dock seats", panel));
  const std::vector<HeldDock> docks = edit.desk.held_docks(view);
  keep_places(edit, std::span(&panel, 1));
  for (const Seating &seating : way) {
    if (seating.gives_none(seating.half))
      return;
    if (!seating.gives_none(1 - seating.half)) {
      send(edit, edit.desk.hides_line(seating.split, seating.half));
      rescale_held(edit, docks, edit.desk.maximize_holds(edit.view()), nullptr);
      return;
    }
  }
  give_back_hiding(edit, way, docks);
}

// A copy a split or a plus added, named by the panel holding it or, in a stack, by its
// tab, goes alone. Whether one went; not for a panel holding none, as one its desk's
// lines add.
bool close_copy(Edit &edit, const std::string &panel) {
  const VP::View &view = edit.view();
  std::string seated = panel;
  if (!seating_of(view, panel + std::string(bar_node))) {
    const std::optional<Holder> holder = holder_named(edit.call, view, panel);
    if (holder && !holder->halves.empty() && remove_added(edit, view, panel))
      return true;
    if (holder)
      seated = holder->panel;
  }
  const std::optional<Content> held = content_of(view, seated);
  return held && remove_held(edit, *held);
}

// The kinds of its desk a panel is, which panel close lets go; none for a panel no
// desk's lines add, as a desk's own docking seats. A node a panel holds goes alone or
// not at all, so a tab's x, which names its node, never takes a whole kind.
std::vector<std::string> kinds_closing(Edit &edit, const std::string &panel) {
  const VP::View &view = edit.view();
  if (!seating_of(view, panel + std::string(bar_node))) {
    const std::optional<Holder> holder = holder_named(edit.call, view, panel);
    throw std::runtime_error(
        holder ? std::format("{} stays, as no other of its kind does; panel close {} "
                             "lets its kind go",
                             panel,
                             holder->panel)
               : std::format("{} is no panel a dock seats", panel));
  }
  std::vector<std::string> going;
  const std::vector<std::string> kinds = edit.desk.kinds_of(view, panel);
  for (const std::string &kind : edit.desk.every_kind)
    if (edit.desk.nested() && std::ranges::find(kinds, kind) != kinds.end())
      going.push_back(kind);
  if (going.empty())
    throw std::runtime_error(std::format(
        "{} is no kind its desk's lines add, so it stays: panel hide hides it", panel));
  return going;
}

// The copies a split or a plus added of the kinds a close lets go, each with what it
// came with, as pins' previews.
void remove_copies(Edit &edit, std::span<const std::string> going) {
  const auto copies = [&](const auto *chain, std::string_view port) {
    const VP::View &view = edit.view();
    const VP::Connection *const last = connection_into(view, edit.desk.docking, port);
    if (!last || std::ranges::find(going, kind_of_chain(chain)) == going.end())
      return std::vector<std::string>();
    std::vector<std::string> names =
        chain_to(view, chain_head(view, last->from.node, port));
    std::erase_if(names, [&](const std::string &each) {
      return !edit.desk.owns(each) || !edit.desk.added(each);
    });
    return names;
  };
  for (const std::string &editor : copies(edit.desk.editors, editors_port))
    remove_copy(edit, editor, editors_port);
  for (const std::string &graph : copies(edit.desk.graphs, graphs_port))
    remove_graph(edit, graph);
  for (const std::string &terminal : copies(edit.desk.terminals, terminals_port))
    if (edit.view().node(terminal))
      remove_copy(edit, terminal, terminals_port);
  // Pins and decks chain by nothing, so by the kind each was given as it came (F-382).
  std::vector<VP::Node> outputs;
  for (const VP::Node &node : edit.view().nodes)
    if ((node.recipe == pins_recipe || node.recipe == deck_recipe) &&
        edit.desk.owns(node.name) && edit.desk.not_written(node.name) &&
        std::ranges::find(going, param_value(node, kind_param)) != going.end())
      outputs.push_back(node);
  for (const VP::Node &node : outputs)
    if (node.recipe == pins_recipe)
      remove_pins(edit, node.name);
    else
      remove_deck(edit, node.name);
}

// The panels the docking part added that seat only kinds a close lets go, as one an
// editor torn out of a stack went into, go, as the desk lets go only the nodes its
// files add (Desks' let_go), so none stays behind holding nothing: with the dock
// seating it, where the docking part added that too; else that dock's half stays
// empty, where the desk's lines seat the kind as it comes back.
void remove_rooms(Edit &edit, std::span<const std::string> going) {
  std::vector<std::string> rooms = edit.desk.panels_seated(edit.view());
  std::erase_if(rooms, [&](const std::string &room) {
    const std::vector<std::string> kinds = edit.desk.kinds_of(edit.view(), room);
    return !edit.desk.not_written(room) || kinds.empty() ||
           !std::ranges::all_of(kinds, [&](const std::string &kind) {
             return std::ranges::find(going, kind) != going.end();
           });
  });
  for (const std::string &room : rooms) {
    if (!feeding(edit.view(), room + std::string(bar_node)))
      continue;
    leave(edit, room);
    send(edit, std::format("node remove keep {}", room));
  }
}

// A copy the docking part added goes alone. Else its desk lets the kinds a panel is
// go, every panel of them with its nodes, so they cost nothing, as a desk comes
// without a kind its panels param leaves out: the copies the docking part added go
// first, as the desk takes only the nodes its files add (Desks' let_go), and show of
// the panel adds the kinds back. An editor's changes would go unasked, so they refuse
// it, but forced (A02).
void close_panel(Edit &edit, const std::string &panel, bool force) {
  if (close_copy(edit, panel)) {
    forget_place(edit, panel);
    return edit.call.reply(std::format("closed {}, a copy alone: its kind stays", panel));
  }
  const std::vector<std::string> going = kinds_closing(edit, panel);
  const auto closes_kind = [&](const std::string &kind) {
    return std::ranges::find(going, kind) != going.end();
  };
  // Those the view names now, so a close before it in its frame holds (F-402).
  const std::vector<std::string> panels = edit.desk.panels_named(edit.view());
  std::string listed;
  for (const std::string &kind : edit.desk.every_kind)
    if (std::ranges::find(going, kind) == going.end() &&
        std::ranges::find(panels, kind) != panels.end())
      listed.append(listed.empty() ? "" : ",").append(kind);
  if (listed.empty())
    throw std::runtime_error(
        std::format("{} is the last kind of panel its desk holds", VP::joined(going)));
  if (!force && edit.desk.editors &&
      std::ranges::find(going, kind_of_chain(edit.desk.editors)) != going.end())
    for (const VP_VIEW::Editor *const editor : *edit.desk.editors)
      if (edit.desk.owns(editor->name()) && !editor->unsaved().empty())
        throw std::runtime_error(std::format(
            "{} stays, as its editor would go with it, and {}; panel close force "
            "drops them",
            panel,
            editor->unsaved()));
  for (const std::string &each : edit.desk.panels_seated(edit.view()))
    if (std::ranges::any_of(edit.desk.kinds_of(edit.view(), each), closes_kind))
      forget_place(edit, each);
  remove_copies(edit, going);
  remove_rooms(edit, going);
  send(edit, std::format("param set {} {} {}", edit.desk.docking, panels_param, listed));
  edit.call.reply(
      std::format("closed the {} panel, nodes and all: panel show {} brings it "
                  "back",
                  VP::joined(going),
                  panel));
}

} // namespace
