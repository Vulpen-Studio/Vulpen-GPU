#pragma once

#include "Desk.h"
#include "Docks.h"
#include "Edit.h"
#include "Kept.h"
#include "Places.h"
#include "Room.h"
#include "Seating.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Links.h"
#include "shared/Words.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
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
// namespace of the one file that builds the part. What a line adds beside what a desk
// came with, and lets go again: a graph, a terminal, an editor or pins more, each chained
// as those before it, handing on what it held as it goes.
namespace {

// "And God blessed them, and God said unto them, Be fruitful, and multiply, and replenish
// the earth, and subdue it: and have dominion over the fish of the sea, and over the fowl
// of the air, and over every living thing that moveth upon the earth." Genesis 1:28

// The most graphs a desk seats, or a view without desks, as splits add them: a few
// compare, more crowd.
constexpr std::size_t most_graphs = 10;
// So too the terminals, as splits and chats moved out add them.
constexpr std::size_t most_terminals = 10;
// The previews drawing pins a move added, in an output panel of their own, as a pin's
// tab dragged out goes into, named for the output panel's kind; and the half of the
// switch the desk's own pins stand in that shows the project.
constexpr std::string_view previews_recipe = "previews";
constexpr std::string_view previews_port = "previews";
constexpr std::string_view project_half = "first";

// A copy of a chained content: its node in the chain, and what a panel holds of it.
struct Copy {
  std::string node;
  Content content;
};

// The words a terminal going kept typed in its tabs go first, so a terminal later given
// its name, as a split's next terminal2, never reads them back as its own (A03); one
// that cannot go refuses the line, before anything else went. Undo brings the terminal
// back without them, as it keeps nothing in .vulpen/.
void drop_drafts(Edit &edit, std::string_view terminal) {
  if (!edit.desk.terminals)
    return;
  for (const VP_VIEW::Terminal *const each : *edit.desk.terminals)
    if (const std::filesystem::path &folder = each->drafts();
        each->name() == terminal && !folder.empty())
      for (const std::string &name : edit.call.files().list(folder.string()))
        if (!name.ends_with('/'))
          edit.call.files().remove((folder / name).string());
}

// The graph linked with a terminal going lets go of it, so a terminal later given its
// name is linked with none.
void unlink_terminal(Edit &edit, const std::string terminal) {
  const VP::Connection *const place = connection_into(edit.view(), terminal, place_port);
  if (!place)
    return;
  const std::string graph = place->from.node; // copied: a line replaces the view
  if (held_param(edit.view(), graph, linked_param) == tab_key(terminal))
    send(edit, std::format("param unset {} {}", graph, linked_param));
}

// A copy the docking part added goes, by its node in the chain: the panel holding it
// alone goes too, the dock seating that panel giving its other half its place, or from
// a stack the stack goes, leaving its panel the content beside it; and the chain closes
// over it, the one before it handing on what it handed on, all of it while that one is
// its own, only the next one's before while it is another desk's (Chains.h).
void remove_copy(Edit &edit, std::string_view chained, std::string_view chain_port) {
  const VP::View &view = edit.view();
  const std::string content(parent_of(chained));
  // Copied first: each edit replaces the view these point into.
  const std::string finder = finder_of(view, chained);
  const std::array<std::string, 2> going{content, finder};
  const std::vector<std::string> closing =
      chain_closing(view,
                    chain_to(view, chain_head(view, std::string(chained), chain_port)),
                    chain_port,
                    going,
                    [&](std::string_view member) { return edit.desk.owns(member); });
  if (chain_port == terminals_port) {
    drop_drafts(edit, chained);
    unlink_terminal(edit, std::string(chained));
  }
  remove_seated(edit, room_in(edit.view(), finder.empty() ? content : finder));
  if (!finder.empty())
    send(edit, std::format("node remove keep {}", finder));
  send(edit, std::format("node remove keep {}", content));
  for (const std::string &line : closing)
    send(edit, line);
}

// A graph goes, and a graph of its desk that stays hands on what it handed on but its
// chain and tabs, as its place to the terminals' prompts and where it is to the menus:
// the last of them as the view chains them, which names one added this frame too.
void remove_graph(Edit &edit, const std::string graph) {
  std::string staying;
  for (const std::string &each :
       chain_to(edit.view(), chain_head(edit.view(), graph, graphs_port)))
    if (each != graph && edit.desk.owns(each))
      staying = each;
  // The terminal linked with it stays where the two are.
  if (!held_param(edit.view(), graph, linked_param).empty())
    send(edit, std::format("cli unlink {}", graph));
  std::vector<VP::Connection> handed;
  for (const VP::Connection &each : edit.view().connections)
    if (!staying.empty() && each.from.node == graph && each.from.port != graphs_port &&
        each.from.port != tabs_port) {
      VP::Connection on{.name = each.name, .from = {staying, each.from.port}};
      std::ranges::copy_if(each.to, std::back_inserter(on.to), [&](const auto &to) {
        return !VP::within(to.node, parent_of(graph));
      });
      if (!on.to.empty())
        handed.push_back(std::move(on));
    }
  remove_copy(edit, graph, graphs_port);
  for (VP::Connection &each : handed) {
    if (const VP::Connection *const had =
            connection_from(edit.view(), each.from.node, each.from.port)) {
      each.to.insert(each.to.begin(), had->to.begin(), had->to.end());
      send(edit, std::format("disconnect {}", had->name));
    }
    const std::string nest = std::format("{}.", VP::short_name(edit.desk.parent));
    each.name = free_name(edit,
                          edit.desk.nested() && each.name.starts_with(nest)
                              ? std::string_view(each.name).substr(nest.size())
                              : std::string_view(each.name));
    connect(edit, each);
  }
}

// Pins a move added go, with the panel holding them and the previews drawing them.
void remove_pins(Edit &edit, const std::string pins) {
  const VP::Connection *const drawing = connection_from(edit.view(), pins, previews_port);
  const std::vector<VP::Endpoint> drawers =
      drawing ? drawing->to : std::vector<VP::Endpoint>();
  remove_seated(edit, pins);
  send(edit, std::format("node remove keep {}", pins));
  for (const VP::Endpoint &drawer : drawers)
    send(edit, std::format("node remove keep {}", drawer.node));
}

// A panel's content goes: a graph or a terminal while another of its desk stays, a
// copy of pins, or of an editor, which hands its files on as it goes, changes and all,
// so nothing is lost. Whether one went.
bool remove_held(Edit &edit, const Content &held) {
  const VP::View &view = edit.view();
  if (const VP_VIEW::Editor *const editor = edit.desk.editor_of(held);
      editor && edit.desk.added(editor->name())) {
    remove_copy(edit, editor->name(), editors_port);
    return true;
  }
  // By the view, as one a line of this frame added has bound no operator yet, so no
  // chain's object names it: a script closing the copy it just split, or the one it
  // split it off, runs as the lines typed frames apart do (V08).
  if (edit.desk.spare(view, held.tabs.node, graphs_port)) {
    remove_graph(edit, held.tabs.node);
    return true;
  }
  if (edit.desk.spare(view, held.tabs.node, terminals_port)) {
    remove_copy(edit, held.tabs.node, terminals_port);
    return true;
  }
  if (const VP::Node *const pins = view.node(held.tabs.node);
      pins && pins->recipe == pins_recipe && edit.desk.owns(pins->name) &&
      edit.desk.not_written(pins->name)) {
    remove_pins(edit, pins->name);
    return true;
  }
  return false;
}

// The words typed in each conversation's tab a terminal folding into another held,
// moved to the file the one taking the tab keeps them in, which reads it as the tab
// comes, so they go where the tab goes; where that one keeps some already, its own
// stay.
void hand_drafts(Edit &edit,
                 const VP_VIEW::Terminal &from,
                 const VP_VIEW::Terminal &to,
                 std::span<const std::string> chats) {
  if (from.drafts().empty() || to.drafts().empty())
    return;
  const std::vector<std::string> kept = edit.call.files().list(from.drafts().string());
  const std::vector<std::string> there = edit.call.files().list(to.drafts().string());
  const auto listed = [](std::span<const std::string> names,
                         const std::filesystem::path &file) {
    return std::ranges::find(names, file.filename().string()) != names.end();
  };
  for (const std::string &each : chats)
    if (const std::size_t chat = VP::number_in<std::size_t>(each).value_or(0); chat > 0) {
      const std::filesystem::path going = from.draft(chat);
      const std::filesystem::path coming = to.draft(chat);
      if (listed(kept, going) && !listed(there, coming))
        edit.call.files().rename(going.string(), coming.string());
    }
}

// The line that shows a conversation's tab a terminal holds, for the view its desk is
// for, as a line sent from here names none.
std::string
chat_line_of(Edit &edit, const VP_VIEW::Terminal &terminal, std::size_t chat) {
  return desk_line(
      terminal.project(), edit.call.commands().current(), terminal.chat_line(chat));
}

// A terminal a split added goes, the terminal taking its conversations' tabs after its
// own, with what they show, and showing the one it showed, and the keys going there if
// it had them.
void fold_terminal(Edit &edit, VP_VIEW::Terminal &terminal, VP_VIEW::Terminal &taking) {
  // Copied first: each edit replaces the view, and binds the terminals anew.
  const std::string leaving = terminal.name();
  const std::string took = taking.name();
  const std::size_t chat = terminal.shown();
  const std::string showing =
      chat > 0 ? chat_line_of(edit, terminal, chat) : std::string();
  const VP::View &view = edit.view();
  const std::vector<std::string> had = chats_held(view, taking);
  std::vector<std::string> chats = had;
  for (std::string &each : chats_held(view, terminal))
    if (std::ranges::find(chats, each) == chats.end())
      chats.push_back(std::move(each));
  const bool typed_here = edit.desk.typed && edit.desk.typed->focus == leaving;
  hand_drafts(edit, terminal, taking, chats_held(view, terminal));
  taking.take_tabs(terminal);
  if (chats != had) // one holding no conversation's tab, as cli new adds, hands none
    send(edit, chats_line(took, chats));
  remove_copy(edit, leaving, terminals_port);
  if (chat > 0)
    edit.later.showing = {.line = showing, .binds = edit.desk.binds};
  if (typed_here)
    send(edit, std::format("focus {}", took));
}

// Pins a move added go, the pins taking theirs after their own, each once, and showing
// the one they showed.
void fold_pins(Edit &edit, const std::string pins, const std::string &into) {
  // Copied first: each edit replaces the view these point into.
  const VP::View &view = edit.view();
  const VP::Node &node = *view.node(pins);
  const std::string shown(param_value(node, shown_param));
  std::vector<std::string> taking =
      split_names(param_value(*view.node(into), holds_param));
  for (const std::string &pin : split_names(param_value(node, holds_param)))
    if (std::ranges::find(taking, pin) == taking.end())
      taking.push_back(pin);
  remove_pins(edit, pins);
  if (!taking.empty())
    send(edit,
         std::format("param set {} {} {}", into, holds_param, joined_names(taking)));
  if (!shown.empty())
    send(edit, std::format("param set {} {} {}", into, shown_param, shown));
}

// Pins of their own for the project, in a new panel of the kind of the one given, as an
// output panel, beside the target, or in its middle as a tab, holding the pin given,
// shown, or none, as graph pin then fills them; named for that kind, which they take as
// theirs; drawn by previews of their own, added after the panel, so the picture draws
// over its ground. Listed before the docking part, as the panel's tabs, which read
// theirs, then draw under its marks.
void add_pins(Edit &edit,
              const std::string &project,
              const std::string &pin,
              const std::string &panel,
              const std::string &target,
              std::string_view side) {
  const VP::View &view = edit.view();
  const std::string parent(parent_of(target));
  const std::string kind(kind_of(panel));
  const std::string into = free_node(view, std::format("{}.{}", parent, kind));
  const std::string drawn =
      free_node(view, std::format("{}.pin-{}", parent, previews_recipe));
  std::string add = std::format("node add {} recipe={} param={}={} param={}={}",
                                into,
                                pins_recipe,
                                project_param,
                                project,
                                kind_param,
                                kind);
  if (!pin.empty())
    add += std::format(" param={}={} param={}={}", holds_param, pin, shown_param, pin);
  send(edit, add);
  send(edit, std::format("node move {} {}", into, edit.desk.docking));
  seat_or_join(
      edit,
      {.area = {{into, std::string(area_port)}}, .tabs = {into, std::string(tabs_port)}},
      panel,
      target,
      side);
  send(edit, std::format("node add {} recipe={}", drawn, previews_recipe));
  send(edit, std::format("node move {} {}", drawn, edit.desk.docking));
  connect(
      edit,
      {.name = free_name(edit, std::format("{}-{}", VP::short_name(into), previews_port)),
       .from = {into, std::string(previews_port)},
       .to = {{drawn, std::string(previews_port)}}});
}

// A content goes from a stack, named as its tab's close mark names it: a graph or a
// terminal by its node in the chain, while another of its desk stays, pins the docking
// part added by their node; false for any other.
bool remove_added(Edit &edit, const VP::View &view, const std::string &node) {
  if (edit.desk.spare(view, node, graphs_port)) {
    remove_graph(edit, node);
    return true;
  }
  if (edit.desk.spare(view, node, terminals_port)) {
    remove_copy(edit, node, terminals_port);
    return true;
  }
  const VP::Node *const pins = view.node(node);
  if (!pins || pins->recipe != pins_recipe || !edit.desk.not_written(node))
    return false;
  remove_pins(edit, node);
  return true;
}

// A node named fresh like the one given, with the params given, listed before the
// docking part as a panel is: it takes what that one takes, through each connection
// reaching a node inside it, but its room, its place in a chain and a graph's place.
void add_like(Edit &edit,
              const std::string &like,
              const std::string &fresh,
              std::span<const VP::Param> params) {
  const VP::View &view = edit.view();
  const std::string own = like + ".";
  std::vector<VP::Connection> grown;
  for (const VP::Connection &connection : view.connections) {
    VP::Connection more{.name = connection.name, .from = connection.from};
    for (const VP::Endpoint &to : connection.to)
      if (to.node.starts_with(own) && to.port != area_port && to.port != before_port &&
          to.port != place_port)
        more.to.push_back({fresh + to.node.substr(like.size()), to.port});
    if (!more.to.empty())
      grown.push_back(std::move(more));
  }
  // A value holding a blank, as the folder a graph shows may, is no part of a word of
  // node add, so a line of its own sets it, as the desks keep one (F-378).
  std::string add = std::format("node add {} recipe={}", fresh, view.node(like)->recipe);
  std::vector<std::string> sets;
  for (const VP::Param &param : params)
    if (param.value.find_first_of(VP::blanks) == std::string::npos)
      add += std::format(" param={}={}", param.key, param.value);
    else
      sets.push_back(set_line(fresh, param.key, param.value));
  send(edit, add);
  for (const std::string &line : sets)
    send(edit, line);
  send(edit, std::format("node move {} {}", fresh, edit.desk.docking));
  for (const VP::Connection &connection : grown)
    connect(edit, connection);
}

// A content of a chained kind, an editor, a graph or a terminal, copied by its node in
// the chain, with its find bar, whose host is then the copy: each takes what the one
// copied takes but its room, its place in the chain and a graph's place, and, given
// params, the copied one's params but the one named without, as a graph's where it is,
// and not a terminal's conversations, and, given none, its kind and its project alone,
// as an editor's copy opens none of the files of the one copied. The copy goes in
// the chain just before the last, which answers the kind's commands, so that one stays
// (Chains.h). Returns its node in the chain, as ide.graph2.graph for ide.graph.graph,
// and what a panel holds of it: the room of its find bar, else its own, and its tabs.
Copy add_copy(Edit &edit,
              std::string_view chained,
              std::string_view chain_port,
              const std::string last, // copied, as split's graph is
              bool params,
              std::string_view without = {}) {
  // Copied first: each edit replaces the view these point into.
  const VP::View &view = edit.view();
  const std::string content(parent_of(chained));
  const std::string fresh = numbered(view, content);
  const std::string node = fresh + std::string(chained.substr(content.size()));
  const std::string room = room_in(view, content);
  const std::string finder = finder_of(view, chained);
  const std::string finder_fresh =
      finder.empty() ? std::string() : numbered(view, finder);
  const std::string finder_room = finder.empty() ? std::string() : room_in(view, finder);
  std::vector<VP::Param> finding =
      finder.empty() ? std::vector<VP::Param>() : view.node(finder)->params;
  for (VP::Param &param : finding)
    if (param.key == host_param)
      param.value = node;
  // A copy given no params still takes its kind, so the rules for its chain hold for
  // its panel too, as an editor's unsaved files keep it, and its project, so it answers
  // for its own desk alone: one naming none answers for every desk (Presented.h).
  const std::string_view own = chained.substr(content.size() + 1);
  const std::array<std::string, 2> kept{std::format("{}.{}", own, kind_param),
                                        std::format("{}.{}", own, project_param)};
  std::vector<VP::Param> given = view.node(content)->params;
  std::erase_if(given, [&](const VP::Param &param) {
    return param.key == without ||
           (!params && std::ranges::find(kept, param.key) == kept.end());
  });
  // The find bar first, as the manifest lists its own before what it finds in.
  if (!finder.empty())
    add_like(edit, finder, finder_fresh, finding);
  add_like(edit, content, fresh, given);
  Copy copy{
      .node = node,
      .content = {.area = {{fresh + room.substr(content.size()), std::string(area_port)}},
                  .tabs = {node, std::string(tabs_port)}}};
  if (!finder.empty()) {
    const std::string found = finder_fresh + finder_room.substr(finder.size());
    connect(edit,
            {.name = free_name(
                 edit, std::format("{}-{}", VP::short_name(finder_fresh), rest_port)),
             .from = {found, std::string(rest_port)},
             .to = copy.content.area});
    copy.content.area = {{found, std::string(area_port)}};
  }
  for (const std::string &line : chain_splicing(
           edit.view(),
           node,
           chain_port,
           last,
           free_name(edit, std::format("{}-{}", VP::short_name(fresh), chain_port))))
    send(edit, line);
  return copy;
}

// A text-area like the editor's, in a panel of its own beside the target, or in its
// middle as a tab. Returns its text node.
std::string add_editor(Edit &edit,
                       const VP_VIEW::Editor &editor,
                       const std::string &panel,
                       const std::string &target,
                       std::string_view side) {
  const Copy text = add_copy(
      edit, editor.name(), editors_port, edit.desk.editors->back()->name(), false);
  seat_or_join(edit, text.content, panel, target, side);
  return text.node;
}

// A copy beside the panel it splits needs room to be read in, as a terminal its prompt
// and a word after it: one split again and again would leave panels no wider than a
// letter. A copy joining its panel as a tab takes none, and a docking no room has laid
// out yet has none to measure.
constexpr glm::uvec2 least_copy{20, 4};
void check_room(const Edit &edit, const std::string &panel, std::string_view side) {
  const Desk &desk = edit.desk;
  if (side == middle || desk.docks_area.extent.x == 0 || desk.docks_area.extent.y == 0)
    return;
  const glm::length_t along = side == "left" || side == "right" ? 0 : 1;
  const VP_VIEW::Rect area =
      area_of(edit.view(), panel + std::string(bar_node), desk.docks_area, cut_written);
  const auto room = static_cast<std::uint32_t>(static_cast<float>(area.extent[along]) *
                                               edit.share.value_or(even)) /
                    desk.font->font.cell[along];
  if (room < least_copy[along])
    throw std::runtime_error(
        std::format("{} has no room for one more at its {}: it would be {} {} {}, and {} "
                    "is the least it can be read in; widen the panel or the window, or "
                    "close one first",
                    panel,
                    side,
                    room,
                    along == 0 ? "letters" : "rows",
                    along == 0 ? "wide" : "tall",
                    least_copy[along]));
}

// A graph splits beside itself into a copy showing what it shows from where it is, in
// a panel of its own at the side given, or in the middle as a tab of its own panel. It
// brings no terminal, so the desk keeps one terminal tab, and is linked with none.
void split(Edit &edit,
           const std::string graph, // copied: an edit may rebind the node naming it
           const std::string &panel,
           std::string_view side) {
  if (std::ranges::count_if(*edit.desk.graphs, [&](const VP_VIEW::Graph *seated) {
        return edit.desk.owns(seated->name());
      }) >= static_cast<std::ptrdiff_t>(most_graphs))
    throw std::runtime_error(
        std::format("{} seats {} graphs at most; panel close takes an added one away",
                    edit.desk.nested() ? "a desk" : "a view",
                    most_graphs));
  check_room(edit, panel, side);
  const Copy copy = add_copy(edit,
                             graph,
                             graphs_port,
                             edit.desk.graphs->back()->name(),
                             true,
                             std::format("{}.{}", VP::short_name(graph), linked_param));
  seat_or_join(edit, copy.content, panel, panel, side);
}

// A copy of the terminal, holding no conversation's tab, where seat puts what a panel
// holds of it, its prompt showing where the graph the terminal's shows is. Returns its
// node in the chain.
template <class Seat>
std::string
add_terminal(Edit &edit, const VP_VIEW::Terminal &terminal, const Seat &seat) {
  if (std::ranges::count_if(*edit.desk.terminals, [&](const VP_VIEW::Terminal *seated) {
        return edit.desk.owns(seated->name());
      }) >= static_cast<std::ptrdiff_t>(most_terminals))
    throw std::runtime_error(
        std::format("{} seats {} terminals at most; panel close takes an added one away",
                    edit.desk.nested() ? "a desk" : "a view",
                    most_terminals));
  // Copied first: each edit replaces the view these point into.
  const std::string name = terminal.name();
  const VP::Connection *const place = connection_into(edit.view(), name, place_port);
  std::optional<VP::Connection> placed = place ? std::optional(*place) : std::nullopt;
  const Copy copy = add_copy(edit,
                             name,
                             terminals_port,
                             edit.desk.terminals->back()->name(),
                             true,
                             chats_of(name));
  seat(copy.content);
  if (placed) {
    placed->to = {{copy.node, std::string(place_port)}};
    connect(edit, *placed);
  }
  return copy.node;
}

// A terminal splits beside itself into one more, its own tab alone, which takes the
// keys, as cli new asks for one. A copy of one holding conversations' tabs alone took
// that word with its params, and shows its own tab, as it holds no other.
void split_terminal(Edit &edit,
                    const VP_VIEW::Terminal &terminal,
                    const std::string &panel,
                    std::string_view side) {
  check_room(edit, panel, side);
  const bool alone = holds_chats_alone(edit.view(), terminal);
  const std::string took = add_terminal(edit, terminal, [&](const Content &content) {
    seat_new(edit, content, panel, panel, side);
  });
  if (alone)
    send(edit, std::format("param set {} {} {}", took, on_param, on_window));
  send(edit, std::format("focus {}", took));
}

// A deck the docking part added goes, with the panel holding it, as an editor it added
// does.
void remove_deck(Edit &edit, const std::string &deck) {
  remove_seated(edit, deck);
  send(edit, std::format("node remove keep {}", deck));
}

} // namespace
