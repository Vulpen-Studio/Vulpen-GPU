#pragma once

#include "contracts/Editors.h"
#include "contracts/Font.h"
#include "contracts/Graphs.h"
#include "contracts/Rect.h"
#include "contracts/Seats.h"
#include "contracts/Terminals.h"
#include "contracts/Typed.h"
#include "Docks.h"
#include "Kept.h"
#include "Places.h"
#include "runtime/View.h"
#include "shared/Chains.h"
#include "shared/Connections.h"
#include "shared/Halves.h"
#include "shared/Links.h"
#include "shared/Panels.h"
#include "shared/Strip.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Docking.cpp includes this header, as Docks.h and Places.h, so what it holds stays
// in the unnamed namespace of the one file that builds the part.
namespace {

// "Ye are our epistle written in our hearts, known and read of all men:"
// 2 Corinthians 3:2

// The recipe of a bar, which between a docking's area and what it seats leaves a side of
// that room free, as the seams the desks are framed by.
constexpr std::string_view bar_recipe = "bar";
// The recipe of a picture file open in an output panel, whose switch param names the
// switch it shows behind and whose file param the file, empty for none.
constexpr std::string_view image_recipe = "image-file";
// The keys part's, whose focus names the node the panel framed holds.
constexpr std::string_view typed_port = "typed";
// Where a panel's strip, and a dock's split, take the font's metrics.
constexpr std::string_view font_port = "font";
// The port an editor's text nodes chain by, the editors they hand on, as the text part
// names it; the one taking the editors before is Chains.h's.
constexpr std::string_view editors_port = "editors";
// So too a graph's and a terminal's, and the port a graph hands where it is to the
// terminal whose prompt shows it, which pairs them.
constexpr std::string_view graphs_port = "graphs";
constexpr std::string_view terminals_port = "terminals";
constexpr std::string_view place_port = "place";

using VP_VIEW::Seated;

// A dock seated in the room a maximize holds, its axis, and where it lies along it, in
// the room as it is, as a line finds it before it changes the view.
struct HeldDock {
  std::string split;
  glm::length_t along = 0;
  std::pair<float, float> was;
};

// A panel a line gave room again, and where each seam lay before that line, so a push
// knows which a divider dragged while the panel hid took into its room.
struct Revealed {
  std::string panel;
  Spots before;
};

// The panels a fit is for, those a line showed or moved and those it gave room again,
// and of them the latter; and where each seam lay before the first line, so the fit
// knows every seam the lines moved. Waiting for a room with size, the seams the lines'
// pushes moved, which the fit may move too, and what those pushes owe (Owed).
struct Fitting {
  std::vector<std::string> panels;
  std::vector<Revealed> revealed;
  Spots before;
  std::vector<std::string> moved;
  std::vector<Owed> owed;
};

// The split the docking's room feeds, its outermost dock's, and that room's name.
struct Outermost {
  std::string split;
  std::string room;
};

// Where a panel lists a tab: the content that does, how many that one lists, and the
// stack it is in, innermost, with its half; no stack for a content alone in its panel.
struct TabAt {
  Content content;
  std::size_t count = 0;
  std::string stack;
  std::size_t half = 0;
};

// What a line to the docks may read (RV11): which docking it goes to, what that one's
// host connects, and the panels as its docks laid them out last. The docking fills it as
// it binds and lays its docks out; its commands read it and write none of it, as what a
// line changes is the view, which each line reads as those before it left it (A01).
struct Desk {
  std::string docking;   // its node
  std::string parent;    // the node it sits in, inside which it names what it adds
  std::string view_name; // the view it runs in, whose docks it edits
  // The kinds of panel its kinds param lists, as its desk's lines add them.
  std::vector<std::string> every_kind;
  // The view as its manifest writes it, nested as the node it sits in came; none while it
  // cannot be read.
  std::optional<VP::View> manifest;
  // As its host connects them; none for none.
  const VP_VIEW::Editors *editors = nullptr;
  const VP_VIEW::Graphs *graphs = nullptr;
  const VP_VIEW::Terminals *terminals = nullptr;
  const VP_VIEW::Typed *typed = nullptr;
  const VP_VIEW::Metrics *font = nullptr;
  // The kinds its panels param gained, whose panels show once seated.
  std::vector<std::string> gained;
  std::uint64_t binds = 0;      // how often it was bound
  VP_VIEW::Rect docks_area{};   // the last area with size, which a fit fits in
  std::vector<Seated> laid_out; // as the docks lay them out now
  // Of those the one framed, whose content holds the node in focus, as the last cook
  // found it in the view as it runs, where a graph behind its find bar is a node; none
  // for none.
  std::optional<std::size_t> framed;

  // A node as the manifest writes it; none for one it does not, or while it is not read.
  const VP::Node *in_manifest(std::string_view node) const {
    return manifest ? manifest->node(node) : nullptr;
  }

  // Whether lines added a node since, as the manifest, once read, writes no such node.
  bool not_written(std::string_view node) const {
    return manifest && !in_manifest(node);
  }

  // The connection handing on the room its seats sit in: its area's own, or, past each
  // bar that leaves a side of that room free, as the seams framing the desks, the last
  // one's rest; and, given where to, that room's Rect, each bar's rest of it. A panel's
  // own bar, named for its panel, is a seat, no frame. None for a docking with no area.
  const VP::Connection *room_of(const VP::View &view,
                                VP_VIEW::Rect *area = nullptr,
                                glm::uvec2 cell = {}) const {
    const VP::Connection *room = feeding(view, docking);
    for (std::size_t past = 0; room && past < view.nodes.size(); ++past) {
      const VP::Node *framing = nullptr;
      for (const VP::Endpoint &to : room->to)
        if (const VP::Node *const node = view.node(to.node);
            node && to.port == area_port && node->recipe == bar_recipe &&
            !to.node.ends_with(bar_node))
          framing = node;
      const VP::Connection *const rest =
          framing ? connection_from(view, framing->name, rest_port) : nullptr;
      if (!rest)
        break;
      if (area)
        *area = rest_of(*framing, *area, cell);
      room = rest;
    }
    return room;
  }

  // The kinds its panels param names in the view as the lines so far left it, which its
  // own list follows at the bind after.
  std::vector<std::string> panels_named(const VP::View &view) const {
    const std::string_view named = held_param(view, docking, panels_param);
    return named.empty() ? every_kind : split_names(named);
  }

  // Whether a close let a kind go, by that view: its panels param names it no longer,
  // while its desk takes the kind's nodes only at its next cook (F-402).
  bool closed(const VP::View &view, std::string_view kind) const {
    const std::vector<std::string> panels = panels_named(view);
    return std::ranges::find(every_kind, kind) != every_kind.end() &&
           std::ranges::find(panels, kind) == panels.end();
  }

  // Whether a line finds a kind left out: closed, or held by no panel a dock seats in
  // that view, which the panels its last cook seated are a frame or two behind (F-402).
  bool left_out(const VP::View &view, std::string_view kind) const {
    return closed(view, kind) ||
           (std::ranges::find(every_kind, kind) != every_kind.end() &&
            panel_with(view, kind).empty());
  }

  // The panels the docks seat, hidden or not, as a line finds them in that view, where
  // those the last cook seated are a frame or two behind (F-402).
  std::vector<std::string> panels_seated(const VP::View &view) const {
    std::vector<std::string> panels;
    for (const VP::Node &node : view.nodes)
      if (node.recipe == panel_recipe && owns(node.name) &&
          feeding(view, node.name + std::string(bar_node)))
        panels.push_back(node.name);
    return panels;
  }

  // The first of them that holds a kind; empty for none.
  std::string panel_with(const VP::View &view, std::string_view kind) const {
    for (std::string &panel : panels_seated(view)) {
      const std::vector<std::string> kinds = kinds_of(view, panel);
      if (std::ranges::find(kinds, kind) != kinds.end())
        return std::move(panel);
    }
    return {};
  }

  // Why a line finds no panel by a name, and the panel holding its kind now, as a copy
  // does once the panel it was split off closed.
  std::string unfound(const VP::View &view, std::string_view panel) const {
    const std::string_view kind = kind_of(top_of(parent, panel));
    const std::string with = owns(panel) ? panel_with(view, kind) : std::string();
    return std::format("{} is no panel a dock seats, nor a node one holds{}",
                       panel,
                       with.empty() ? std::string()
                                    : std::format("; {} holds the {}", with, kind));
  }

  // The line adding a kind back: its panels param naming it beside those given, in the
  // order its kinds param lists them.
  std::string adding(std::span<const std::string> panels, std::string_view kind) const {
    std::string listed;
    for (const std::string &each : every_kind)
      if (each == kind || std::ranges::find(panels, each) != panels.end())
        listed.append(listed.empty() ? "" : ",").append(each);
    return std::format("param set {} {} {}", docking, panels_param, listed);
  }

  // The line a dock hides a half by, its other half given all of its room.
  static std::string hides_line(std::string_view split, std::size_t half) {
    return std::format("param set {} {} {}", split, hides_param, half_ports[half]);
  }

  // Whether the maximize holds, as the lines so far left the view: a dock it hid a half
  // of hides one still.
  bool maximize_holds(const VP::View &view) const {
    return !maximized_in(view, docking).empty();
  }

  // Whether a dock was seated in the room the maximize holds while it held.
  bool seated_held(const VP::View &view, std::string_view split) const {
    const std::vector<std::string> seated = seated_in(view, docking);
    return std::ranges::find(seated, split) != seated.end();
  }

  // Whether a dock above a seat bounds nothing in the room a maximize holds: one giving
  // the seat's side all, as that maximize hid its other half, or a hide before it did.
  // One seated in the room bounds there, though it hides a half since (F-366).
  bool held_by(const VP::View &view, const Seating &seating) const {
    return seating.gives_none(1 - seating.half) && !seated_held(view, seating.split);
  }

  // Whether a seat is in the room a maximize holds: under a dock it hid a half of, in the
  // half that shows.
  bool held_room(const VP::View &view, std::string_view seat) const {
    const std::vector<std::string> given = maximized_in(view, docking);
    return std::ranges::any_of(way_up(view, seat), [&](const Seating &seating) {
      return seating.gives_none(1 - seating.half) &&
             std::ranges::find(given, seating.split) != given.end();
    });
  }

  // Whether a seat's place along an axis is read in the room a maximize holds, as one
  // that maximize's end moves: it holds, and a dock seated in the room while it held, of
  // that axis, lies above the seat.
  bool
  held_along(const VP::View &view, std::string_view seat, glm::length_t along) const {
    const std::vector<std::string> seated = seated_in(view, docking);
    return std::ranges::any_of(way_up(view, seat), [&](const Seating &seating) {
      return std::ranges::find(seated, seating.split) != seated.end() &&
             cut_written(view, seating.split)->along == along;
    });
  }

  // Whether a dock gives a half none as a person hid what it seats, which stays so till a
  // show; what a maximize hid comes back as that ends.
  bool put_away(const VP::View &view, const Seating &seating, std::size_t half) const {
    const std::vector<std::string> given = maximized_in(view, docking);
    return seating.gives_none(half) &&
           std::ranges::find(given, seating.split) == given.end();
  }

  std::vector<HeldDock> held_docks(const VP::View &view) const {
    std::vector<HeldDock> docks;
    for (const std::string &split : seated_in(view, docking)) {
      const glm::length_t along = cut_written(view, split)->along;
      docks.push_back({split, along, shown_place(view, split, along, true)});
    }
    return docks;
  }

  // Whether panel move splits a panel at its own edge, as a drag then offers: one holding
  // several lets the one it shows go; a graph or a terminal gets a copy beside it, a
  // terminal's taking the conversation's tab it shows; an output panel gives the pin it
  // shows a panel of its own, or an empty one beside it, as its project alone does.
  bool splits(const VP::View &view, const VP::View &top, const std::string &panel) const {
    if (several(view, top, panel) || !deck_in(view, panel).empty() ||
        !pinned_in(view, panel).empty())
      return true;
    const std::optional<Content> held = content_of(view, panel);
    return held && (graph_of(*held) || terminal_in(*held));
  }

  // Whether a panel holds several contents, as a stack, or an editor holding several
  // files, or a deck holding several views hosted, so the one it shows may leave it for a
  // panel beside it; a deck holding fewer in a stack still leaves the stack several.
  bool
  several(const VP::View &view, const VP::View &top, const std::string &panel) const {
    if (const std::string deck = deck_in(view, panel);
        !deck.empty() && held(view, top, deck).size() >= 2)
      return true;
    const std::optional<Content> held = content_of(view, panel);
    if (!held)
      return false;
    if (const VP_VIEW::Editor *const editor = editor_of(*held))
      return editor->count() > 1;
    return !stack_of(view, *held).empty();
  }

  // The kinds a panel holds, each once: one, as a move into it of another refused keeps
  // it, but in a panel a file kept before that holds two (unmix).
  std::vector<std::string> kinds_of(const VP::View &view, std::string_view panel) const {
    std::vector<std::string> kinds;
    if (const std::optional<Content> held = content_of(view, panel))
      kinds_in(view, *held, kinds);
    return kinds;
  }

  // The kinds a content holds, each once: a stack's, both halves'; another's, the kind of
  // the manifest's panel seating it, wherever moves took it since, as ide.output-bar's
  // is output; or, for one a move added, an editor, a graph or a deck, the name of what
  // its tabs come from less the number a second one takes, as ide.editor2's is editor and
  // ide.graph2's, under its find bar ide.graph-find2, graph.
  void kinds_in(const VP::View &view,
                const Content &content,
                std::vector<std::string> &kinds) const {
    if (content.area.empty())
      return;
    if (const std::string stack = stack_of(view, content); !stack.empty()) {
      for (std::size_t half = 0; half < half_ports.size(); ++half)
        if (const std::optional<Content> inside = half_of(view, stack, half))
          kinds_in(view, *inside, kinds);
      return;
    }
    const std::optional<Holder> seated =
        manifest ? holder_of(*manifest, content.area.front().node) : std::nullopt;
    std::string kind(
        kind_of(seated ? std::string_view(seated->panel) : tabs_name(content)));
    if (std::ranges::find(kinds, kind) == kinds.end())
      kinds.push_back(std::move(kind));
  }

  // The deck a panel's content reaches, as the Rect its bar leaves reaches it, as the
  // output panel's, behind its switch, or one alone in a panel; empty for none. Only one
  // this docking owns: a desk the room seats reaches its own deck, its own docking's.
  std::string deck_in(const VP::View &view, std::string_view panel) const {
    for (const VP::Node &node : view.nodes)
      if (node.recipe == deck_recipe && owns(node.name) && holds(view, panel, node.name))
        return node.name;
    return {};
  }

  // The views a deck holds that are hosted beside the view it runs in, in its order.
  std::vector<std::string>
  held(const VP::View &view, const VP::View &top, std::string_view deck) const {
    const VP::Node *const node = view.node(deck);
    std::vector<std::string> views =
        node ? split_names(param_value(*node, holds_param)) : std::vector<std::string>();
    auto hosted = projects(top, view_name);
    std::erase_if(views, [&](const std::string &name) {
      return std::ranges::none_of(
          hosted, [&](const VP::Child &child) { return child.name == name; });
    });
    return views;
  }

  // Inside the node it sits in, nested; any node of its view, sitting at the view's top.
  bool owns(std::string_view node) const {
    return !nested() || (node != parent && VP::within(node, parent));
  }

  // The line showing the tab after the one a panel's terminals show, in its strip's
  // order, as a person put them, so panel focus terminal, as its key, goes round every
  // tab of a panel before the next panel; or, asked for the first, the strip's first.
  // None past its last tab, nor for a panel whose tabs are no terminals'.
  std::string
  tab_line(const VP::View &view, std::string_view panel, bool first = false) const {
    VP_VIEW::Items tabs;
    if (const std::optional<Content> held = content_of(view, panel))
      terminal_tabs(view, *held, true, tabs);
    std::vector<std::size_t> sequence;
    in_order(tabs,
             split_names(held_param(
                 view, std::string(panel) + std::string(tabs_node), order_param)),
             sequence);
    auto shown = sequence.begin();
    if (!first) {
      shown = std::ranges::find_if(sequence,
                                   [&](std::size_t at) { return tabs[at].current; });
      if (shown != sequence.end())
        ++shown;
    }
    return shown == sequence.end() ? std::string() : tabs[*shown].command;
  }

  // The line showing the tab after the one a panel shows, or before it, in its strip's
  // order and round its ends, as a press on that tab sends it; none for a strip of one.
  std::string tab_beside(const VP::View &view,
                         const VP::View &top,
                         std::string_view panel,
                         bool previous) const {
    VP_VIEW::Items tabs;
    if (const std::optional<Content> held = content_of(view, panel))
      tabs_in(view, top, *held, true, tabs);
    std::vector<std::size_t> sequence;
    in_order(tabs,
             split_names(held_param(
                 view, std::string(panel) + std::string(tabs_node), order_param)),
             sequence);
    if (sequence.size() < 2)
      return {};
    const auto shown =
        std::ranges::find_if(sequence, [&](std::size_t at) { return tabs[at].current; });
    const std::size_t count = sequence.size();
    // With none shown, the first after it and the last before it.
    const std::size_t from = shown == sequence.end()
                                 ? (previous ? 0 : count - 1)
                                 : static_cast<std::size_t>(shown - sequence.begin());
    return tabs[sequence[(from + (previous ? count - 1 : 1)) % count]].command;
  }

  // The tabs of what a content holds, of any kind, in the order its strip lists them, a
  // stack's halves one after the other; those in front current.
  void tabs_in(const VP::View &view,
               const VP::View &top,
               const Content &content,
               bool front,
               VP_VIEW::Items &tabs) const {
    if (const std::string stack = stack_of(view, content); !stack.empty()) {
      for (std::size_t half = 0; half < half_ports.size(); ++half)
        if (const std::optional<Content> each = half_of(view, stack, half))
          tabs_in(view, top, *each, front && half == shown_in(view, stack), tabs);
    } else if (terminal_in(content)) {
      terminal_tabs(view, content, front, tabs);
    } else if (const VP_VIEW::Editor *const editor = editor_of(content)) {
      for (VP_VIEW::Item tab : editor->tabs()) {
        tab.current = tab.current && front;
        tabs.push_back(std::move(tab));
      }
    } else if (const VP_VIEW::Graph *const graph = graph_of(content)) {
      tabs.push_back({.command = std::format("{} {}", focus_line, graph->name()),
                      .current = front,
                      .key = std::string(tab_key(graph->name()))});
    } else {
      output_tabs(view, top, content, front, tabs);
    }
  }

  // What names each tab of a content to a line that moves it (tab_word), in the order its
  // strip lists them.
  std::vector<std::string>
  words_of(const VP::View &view, const VP::View &top, const Content &content) const {
    VP_VIEW::Items tabs;
    tabs_in(view, top, content, false, tabs);
    std::vector<std::string> words;
    for (const VP_VIEW::Item &tab : tabs)
      if (const std::string_view word = tab_word(tab); !word.empty())
        words.emplace_back(word);
    return words;
  }

  // Where a content, or a half of the stack it is, lists the tab named; none for none.
  std::optional<TabAt> listing(const VP::View &view,
                               const VP::View &top,
                               TabAt at,
                               std::string_view word) const {
    const std::vector<std::string> words = words_of(view, top, at.content);
    if (std::ranges::find(words, word) == words.end())
      return std::nullopt;
    at.count = words.size();
    const std::string stack = stack_of(view, at.content);
    if (stack.empty())
      return at;
    for (std::size_t half = 0; half < half_ports.size(); ++half)
      if (const std::optional<Content> each = half_of(view, stack, half))
        if (std::optional<TabAt> inside = listing(
                view, top, {.content = *each, .stack = stack, .half = half}, word))
          return inside;
    return std::nullopt;
  }

  // The last a test finds of what a content holds, a stack's second half before its
  // first, so a tab handed to it stands last in the strip; none for none.
  template <class Test>
  auto last_in(const VP::View &view,
               const Content &content,
               const Test &test) const -> decltype(test(content)) {
    const std::string stack = stack_of(view, content);
    if (stack.empty())
      return test(content);
    for (std::size_t half = half_ports.size(); half-- > 0;)
      if (const std::optional<Content> each = half_of(view, stack, half))
        if (const auto found = last_in(view, *each, test))
          return found;
    return nullptr;
  }

  // The first node of its own using a recipe that a content's room reaches, as the deck
  // or the pins of an output panel's; none for none.
  const VP::Node *
  node_of(const VP::View &view, const Content &content, std::string_view recipe) const {
    std::vector<std::string> room;
    for (const VP::Endpoint &to : content.area)
      room.push_back(to.node);
    const auto found = std::ranges::find_if(view.nodes, [&](const VP::Node &node) {
      return node.recipe == recipe && owns(node.name) && reaches(view, room, node.name);
    });
    return found == view.nodes.end() ? nullptr : &*found;
  }

  // The tabs of an output panel's content: the views its deck holds, then, in the other
  // half of the switch between them, the picture file open and the pins, each by the line
  // the deck, the pins and the switch's tabs give it.
  void output_tabs(const VP::View &view,
                   const VP::View &top,
                   const Content &content,
                   bool front,
                   VP_VIEW::Items &tabs) const {
    const VP::Node *const deck = node_of(view, content, deck_recipe);
    const VP::Node *const pins = node_of(view, content, pins_recipe);
    const std::string switcher(pins ? param_value(*pins, "switch") : std::string_view());
    const VP::Node *const both = deck && pins ? view.node(switcher) : nullptr;
    const bool second = both ? param_value(*both, shown_param) == half_ports[1] : !deck;
    const auto shows = [&](std::size_t half) {
      return std::format("param set {} {} {}", switcher, shown_param, half_ports[half]);
    };
    if (deck) {
      const std::vector<std::string> views = held(view, top, deck->name);
      const std::string shown =
          deck_shows(*deck, shown_by(view), [&](std::string_view name) {
            return std::ranges::find(views, name) != views.end();
          });
      for (const std::string &each : views)
        tabs.push_back({.command = second && each == shown
                                       ? shows(0)
                                       : std::format("view switch {}", each),
                        .current = front && !second && each == shown,
                        .key = each});
    }
    if (!pins)
      return;
    const std::vector<std::string> images = split_names(param_value(*pins, holds_param));
    const std::string pinned(param_value(*pins, shown_param));
    const bool pin = std::ranges::find(images, pinned) != images.end();
    for (const VP::Node &node : view.nodes)
      if (node.recipe == image_recipe && !switcher.empty() &&
          param_value(node, "switch") == switcher && !param_value(node, "file").empty())
        tabs.push_back(
            {.command = pin ? std::format("param unset {} {}", pins->name, shown_param)
                            : shows(1),
             .current = front && second && !pin,
             .key = std::string(tab_key(node.name))});
    for (const std::string &image : images)
      tabs.push_back(
          {.command =
               !second && image == pinned
                   ? shows(1)
                   : std::format("param set {} {} {}", pins->name, shown_param, image),
           .current = front && second && image == pinned,
           .key = image});
  }

  // The tabs of the terminals a content holds, as each names them in its strip: its own
  // first unless it holds conversations alone, then each conversation's; those in front
  // current.
  void terminal_tabs(const VP::View &view,
                     const Content &content,
                     bool front,
                     VP_VIEW::Items &tabs) const {
    if (const std::string stack = stack_of(view, content); !stack.empty()) {
      for (std::size_t half = 0; half < half_ports.size(); ++half)
        if (const std::optional<Content> each = half_of(view, stack, half))
          terminal_tabs(view, *each, front && half == shown_in(view, stack), tabs);
      return;
    }
    const VP_VIEW::Terminal *const terminal = terminal_in(content);
    if (!terminal)
      return;
    const bool alone = holds_chats_alone(view, *terminal);
    if (!alone)
      tabs.push_back({.command = std::format("{} {}", focus_line, terminal->name()),
                      .current = front && terminal->shown() == 0,
                      .key = std::string(tab_key(terminal->name()))});
    for (const std::string &chat : chats_held(view, *terminal))
      if (const std::size_t number = VP::number_in<std::size_t>(chat).value_or(0);
          number > 0)
        tabs.push_back({.command = terminal->chat_line(number),
                        .current = front && terminal->shown() == number,
                        .key = chat});
  }

  // What reads the keys in what a panel shows, in a stack the half it shows: of the keys
  // part's readers, the one whose tabs that hands the strip, else the first its room
  // reaches; none for none.
  std::string reader_of(const VP::View &view, std::string_view panel) const {
    std::vector<std::string> readers;
    for (const VP::Connection &connection : view.connections)
      if (std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
            return to.node == docking && to.port == typed_port;
          }))
        for (const VP::Endpoint &to : connection.to)
          if (to.node != docking)
            readers.push_back(to.node);
    std::optional<Content> held = content_of(view, panel);
    for (std::string stack; held && !(stack = stack_of(view, *held)).empty();)
      held = half_of(view, stack, shown_in(view, stack));
    if (!held)
      return {};
    if (std::ranges::find(readers, held->tabs.node) != readers.end())
      return held->tabs.node;
    std::vector<std::string> room;
    for (const VP::Endpoint &to : held->area)
      room.push_back(to.node);
    for (const std::string &reader : readers)
      if (reaches(view, room, reader))
        return reader;
    return {};
  }

  // What a press on a panel's strip gives the keys first, as a press into it does: what
  // reads them in what the panel shows, none while the panel holds them already; so a
  // tab's line, which the hit part runs at its next cook, acts there: a graph's words go
  // up its own folders, not the folders of the graph in focus before.
  std::string keys_for(const VP::View &view, std::string_view panel) const {
    if (!typed || holds(view, panel, typed->focus))
      return {};
    return reader_of(view, panel);
  }

  // The ratio a dock shows both halves at, as it keeps it while it hides one; where it
  // keeps none, at 0 or 1, as a desk may come or a person may type it, halving, of its
  // place in a whole, as a desk's docks count in, once every dock above it shows, so
  // docks given back in any order halve each its own place, not one place twice (F-366):
  // what a show or a second maximize gives back, in the view as the lines so far left it.
  // fit then keeps each panel a cell, as a seam inside a half may have moved meanwhile.
  float kept_ratio(const VP::View &view, std::string_view split) const {
    const Cut cut = *cut_written(view, split);
    if (both_show(cut.kept))
      return cut.kept;
    if (!connected(view, split, whole_port))
      return even;
    return in_shown(view, split, cut.along, even);
  }

  // Where a seat lies along an axis in the whole its docks count in, as ratios of it,
  // once every panel shows: from the nearest seam of a dock above it before it to the
  // nearest after, else the whole's ends, each dock that gives a half none, as a hide or
  // a maximize leaves it, at the ratio a show gives it back. Ratios alone, as the lines
  // so far left them, so a line reads it before any frame laid the docks out. Held: a
  // seat in the room a maximize holds, read as it is now, each dock the maximize gave
  // the room all of, or that gave it all before, bounding nothing (F-366). Nor does a
  // dock whose other half seats no panel, as a kind its desk let go leaves it: the desk
  // is as one that came without the kind, so a share of the place counts none of its
  // room, and a line's share draws as it reads, after a restart too (V08).
  std::pair<float, float> shown_place(const VP::View &view,
                                      std::string_view seat,
                                      glm::length_t along,
                                      bool held = false) const {
    std::pair<float, float> place{0.0f, 1.0f};
    for (const Seating &seating : way_up(view, seat))
      if (const std::optional<Cut> cut = cut_written(view, seating.split);
          cut && cut->along == along && !(held && held_by(view, seating)) &&
          !(seating.gives_none(1 - seating.half) &&
            !seats(view, seating.split, half_ports[1 - seating.half]))) {
        const float ratio = kept_ratio(view, seating.split);
        if (seating.half == 0)
          place.second = std::min(place.second, ratio);
        else
          place.first = std::max(place.first, ratio);
      }
    return place;
  }

  // A share of a seat's place once every panel shows, along an axis, as a ratio of the
  // whole, in the steps param set keeps, so a dock put there divides that place as the
  // share asks; held, of its place in the room a maximize holds, as shown_place says.
  float in_shown(const VP::View &view,
                 std::string_view seat,
                 glm::length_t along,
                 float share,
                 bool held = false) const {
    return share_in(shown_place(view, seat, along, held), share);
  }

  // Whether a panel shows at least a cell of text each way, laid out in the last room
  // with size; one no room has laid out yet counts as having it, as nothing tells.
  bool has_cell(const VP::View &view, std::string_view panel) const {
    if (docks_area.extent.x == 0 || docks_area.extent.y == 0)
      return true;
    const VP_VIEW::Rect area = area_of(
        view, std::string(panel) + std::string(bar_node), docks_area, cut_written);
    return area.extent.x >= font->font.cell.x && area.extent.y >= font->font.cell.y;
  }

  // Where each seam of the desk lies, as a line reads it before its lines move any.
  Spots spots_of(const VP::View &view) const {
    Spots spots;
    if (const std::string root = outermost_of(view).split; !root.empty())
      spots_in(view, root, whole_place, cut_written, spots);
    return spots;
  }

  // The ratios fit gives the docks of a view as the lines so far left it. The one place
  // that says which docks a fit may move: those on the way of the panels it is for, from
  // the desk down to each, which every dock in a half a show gave room again is too, as
  // a panel it gave room is the panel's below it, and those a push moved, and below a
  // seam the line moved, along its axis, where the room it changed leaves a panel under
  // a cell; never another panel's, so a ratio typed or a resize elsewhere stays (F-366).
  // Before it, each panel given room again gets back the place it had as it hid, latest
  // hid first, so where two places overlap, the one that hid first, whose room a divider
  // took meanwhile, gets it back; the panels in the way keep their size and the one whose
  // divider took the room gives it, as push_room says, so the push alone moves another
  // panel's divider: the one that took the room, and those in the way (F-366).
  // The lines' pushes waiting for a room with size are done but for the share of it a
  // seam takes, which they owe (settle).
  std::vector<std::pair<std::string, float>> fitted(const VP::View &written,
                                                    const Fitting &fitting) const {
    std::vector<std::pair<std::string, float>> ratios;
    VP::View pushed = written; // each push read by the next and the fit
    push_places(pushed, fitting.revealed, docks_area, font->font.cell, ratios);
    settle(pushed,
           fitting.owed,
           docks_area,
           font->font.cell,
           cut_written,
           set_ratio,
           ratios);
    const VP::View &view = pushed;
    const std::string root = outermost_of(view).split;
    if (root.empty())
      return ratios;
    std::vector<std::string> reach = ways_of(view, fitting.panels);
    std::ranges::copy(fitting.moved, std::back_inserter(reach));
    for (const auto &[split, ratio] : ratios)
      reach.push_back(split);
    fit_seams(view,
              root,
              docks_area,
              docks_area,
              font->font.cell,
              cut_written,
              reach,
              moved_since(view, root, fitting.before, cut_written),
              ratios);
    return ratios;
  }

  // Each panel given room again gets back the place it had as it hid, latest hid first,
  // so where two places overlap, the one that hid first gets it back (fitted): pushed in
  // view, a copy, in the room given, and listed; given owed, a room with no size, whose
  // seams' shares the pushes owe (push_room).
  void push_places(VP::View &view,
                   std::span<const Revealed> revealed,
                   const VP_VIEW::Rect &room,
                   glm::uvec2 cell,
                   std::vector<std::pair<std::string, float>> &ratios,
                   std::vector<Owed> *owed = nullptr) const {
    const std::vector<OldPlace> places = places_in(view, docking);
    for (auto old = places.rbegin(); old != places.rend(); ++old)
      if (const auto one = std::ranges::find(revealed, old->panel, &Revealed::panel);
          one != revealed.end()) {
        const std::string bar = old->panel + std::string(bar_node);
        push_room(view,
                  bar,
                  {wanted_span(view, bar, *old, 0), wanted_span(view, bar, *old, 1)},
                  one->before,
                  room,
                  cell,
                  cut_written,
                  set_ratio,
                  ratios,
                  owed);
      }
  }

  // Where a panel given room again should reach along an axis, as ratios of the whole:
  // its place once every panel shows, or in the room a maximize holds as keep_places
  // reads it, grown toward the place it had as it hid only as far as that place's length
  // needs, its end first.
  std::pair<float, float> wanted_span(const VP::View &view,
                                      std::string_view bar,
                                      const OldPlace &old,
                                      glm::length_t along) const {
    const auto [low, high] = shown_place(view, bar, along, held_along(view, bar, along));
    const auto [was_low, was_high] = old.spans[along];
    const float length = was_high - was_low;
    if (high - low >= length - 0.5f / ratio_steps) // within the half step ratios round to
      return {low, high};
    const float end = std::max(high, std::min(was_high, low + length));
    return {std::min(low, std::max(was_low, end - length)), end};
  }

  // Whether a dock's half was empty till its desk added back the kinds its panels are,
  // which its panels param gained and no show showed yet (show_gained).
  bool was_empty(const VP::View &view, const Seating &seating) const {
    std::vector<std::string> panels;
    if (const VP::Connection *const seats =
            connection_from(view, seating.split, half_ports[seating.half]))
      for (const VP::Endpoint &to : seats->to)
        if (to.port == area_port)
          panels_in(view, to.node, panels);
    return std::ranges::all_of(panels, [&](const std::string &panel) {
      return std::ranges::find(gained, kind_of(panel)) != gained.end();
    });
  }

  // The ratio a dock takes as a kind its desk let go comes back into the half its close
  // left empty: the one it kept, as a show gives a panel its size back. But the panel
  // beside it had the half's room meanwhile, and a dock made or moved there since counted
  // none of it for the kind (shown_place), so the old size may reach that panel's far
  // seam: where it would leave the panel a sliver, as a drop counts one (least_left), the
  // two halve that panel's room instead, and a kind back squashes none.
  float back_ratio(const VP::View &view, const Seating &seating) const {
    const float kept = kept_ratio(view, seating.split);
    const std::optional<Cut> cut = cut_written(view, seating.split);
    const VP::Connection *const beside =
        connection_from(view, seating.split, half_ports[1 - seating.half]);
    if (!cut || !beside || !connected(view, seating.split, whole_port))
      return kept;
    const bool low = seating.half == 0; // the panel comes back at the place's low end
    const auto [from, to] = shown_place(view, seating.split, cut->along);
    float seam = low ? to : from;
    for (const VP::Endpoint &end : beside->to)
      if (end.port == area_port) {
        const float near = near_seam(view, end.node, cut->along, low, low ? to : from);
        seam = low ? std::min(seam, near) : std::max(seam, near);
      }
    if ((low ? seam - kept : kept - seam) >= least_left)
      return kept;
    return std::round(((low ? from : to) + seam) / 2.0f * ratio_steps) / ratio_steps;
  }

  // Whether a panel takes a new tab of its kind, as add_tab makes one.
  bool adds_tab(const VP::View &view, std::string_view panel) const {
    if (!pins_of(view, panel).empty() || !deck_in(view, panel).empty())
      return true;
    const std::optional<Content> shown = shown_content(view, panel);
    const VP_VIEW::Terminal *const terminal = shown ? terminal_in(*shown) : nullptr;
    return shown && (graph_of(*shown) || editor_of(*shown) ||
                     (terminal && !terminal->new_chat_line().empty()));
  }

  // The pins a panel's content reaches, shown or not, as the output panel's behind its
  // switch; empty for none. Only pins this docking owns, as deck_in.
  std::string pins_of(const VP::View &view, std::string_view panel) const {
    for (const VP::Node &node : view.nodes)
      if (node.recipe == pins_recipe && owns(node.name) && holds(view, panel, node.name))
        return node.name;
    return {};
  }

  Outermost outermost_of(const VP::View &view) const {
    if (const VP::Connection *const room = room_of(view))
      for (const VP::Endpoint &to : room->to)
        if (to.port == area_port && to.node.ends_with(split_node))
          return {.split = to.node, .room = room->name};
    return {};
  }

  // The half a stack shows: while its switch follows the keys, the one whose room reaches
  // the node with them, as the switch finds it; else the one its param names.
  std::size_t shown_of(const VP::View &view, const std::string &stack) const {
    const std::string switcher = stack + std::string(switch_node);
    if (typed && !typed->focus.empty() && connected(view, switcher, typed_port))
      for (std::size_t half = 0; half < half_ports.size(); ++half)
        if (const VP::Connection *const room =
                connection_from(view, switcher, half_ports[half]))
          for (const VP::Endpoint &to : room->to)
            if (reaches(view, {to.node}, typed->focus))
              return half;
    return shown_in(view, stack);
  }

  // Lays out what a dock's split or a panel's bar seats in its place, which the panel
  // holding the anchor has: all that is not moved yet with it while gathered, as at the
  // start, else it alone.
  void lay_out(const VP::View &view,
               const VP::Endpoint &end,
               const std::string &anchor,
               bool gathered,
               std::vector<std::string> &lines) const {
    if (end.node.ends_with(bar_node)) {
      std::vector<std::string> held;
      held_under(view, end, held);
      if (!gathered)
        for (const std::string &node : held)
          if (node != anchor)
            lines.push_back(std::format("{}{} {} middle", placing, node, anchor));
      return;
    }
    // The dock's own node holds its split's params, as a save writes the view.
    const VP::Node *const dock = end.node.ends_with(split_node) && end.port == area_port
                                     ? view.node(std::string_view(end.node).substr(
                                           0, end.node.size() - split_node.size()))
                                     : nullptr;
    if (!dock)
      return;
    std::array<std::vector<VP::Endpoint>, 2> ends;
    std::array<std::vector<std::string>, 2> held;
    for (std::size_t half = 0; half < half_ports.size(); ++half)
      for (const VP::Connection &connection : view.connections)
        if (connection.from.node == end.node && connection.from.port == half_ports[half])
          for (const VP::Endpoint &to : connection.to) {
            ends[half].push_back(to);
            held_under(view, to, held[half]);
          }
    if (held[0].empty() || held[1].empty()) {
      for (const VP::Endpoint &each : ends[held[0].empty() ? 1 : 0])
        lay_out(view, each, anchor, gathered, lines);
      return;
    }
    const bool first = std::ranges::find(held[0], anchor) != held[0].end();
    const std::string &other = held[first ? 1 : 0].front();
    const bool across = param_value(*dock, "split.axis") != "y";
    // A half hidden has no share, which no move takes: the line gives the one a show
    // gives back.
    float ratio = kept_ratio(view, end.node);
    // In a whole the ratio is of it; a move's share is of the place the dock has.
    if (const auto [low, high] = shown_place(view, end.node, across ? 0 : 1);
        connected(view, end.node, whole_port) && high > low)
      ratio = std::clamp(
          (ratio - low) / (high - low), 1.0f / ratio_steps, 1.0f - 1.0f / ratio_steps);
    lines.push_back(
        std::format("{}{} {} {} {}",
                    placing,
                    other,
                    anchor,
                    across ? (first ? "right" : "left") : (first ? "bottom" : "top"),
                    first ? 1.0f - ratio : ratio));
    for (const VP::Endpoint &each : ends[0])
      lay_out(view, each, first ? anchor : other, first && gathered, lines);
    for (const VP::Endpoint &each : ends[1])
      lay_out(view, each, first ? other : anchor, !first && gathered, lines);
  }

  // Whether a node is a panel of its own that no dock seats, holding something, as one a
  // desk's lines brought back whose place was taken.
  bool unseated(const VP::View &view, std::string_view panel) const {
    const VP::Node *const node = view.node(panel);
    return node && owns(panel) && node->recipe == panel_recipe &&
           !feeding(view, std::string(panel) + std::string(bar_node)) &&
           content_of(view, panel);
  }

  // The pins a panel's content reaches that show a pin, as the output panel's behind its
  // switch; empty for none, or for pins showing none, as while a picture file shows. Only
  // pins this docking owns, as deck_in.
  std::string pinned_in(const VP::View &view, std::string_view panel) const {
    for (const VP::Node &node : view.nodes)
      if (node.recipe == pins_recipe && owns(node.name) &&
          holds(view, panel, node.name)) {
        const std::vector<std::string> held = split_names(param_value(node, holds_param));
        if (std::ranges::find(held, param_value(node, shown_param)) != held.end())
          return node.name;
      }
    return {};
  }

  // The first of a chain's members a test picks; none for none, or with no chain.
  template <class Members, class Test>
  static typename Members::value_type picked(const Members *members, Test test) {
    if (!members)
      return nullptr;
    const auto found = std::ranges::find_if(*members, test);
    return found == members->end() ? nullptr : *found;
  }

  // The editor whose tabs a panel's content hands on; none for none.
  VP_VIEW::Editor *editor_of(const Content &content) const {
    return picked(editors, [&](const VP_VIEW::Editor *editor) {
      return editor->name() == content.tabs.node;
    });
  }

  // The terminal whose tabs a panel's content hands on; none for none.
  VP_VIEW::Terminal *terminal_in(const Content &content) const {
    return picked(terminals, [&](const VP_VIEW::Terminal *terminal) {
      return terminal->name() == content.tabs.node;
    });
  }

  // The terminal a node a panel holds is, or has inside it; none for none.
  VP_VIEW::Terminal *terminal_under(std::string_view node) const {
    return picked(terminals, [&](const VP_VIEW::Terminal *terminal) {
      return VP::within(terminal->name(), node);
    });
  }

  // Whether it sits in a node inside the view's top node, as a desk's docking does in
  // ide.desks.cli, so its panels are that node's, which lines add.
  bool nested() const {
    return parent.find('.') != std::string::npos;
  }

  // The node a content's room goes to first, as graph-find over graph, inside the node
  // the docking sits in.
  std::string_view content_name(const Content &content) const {
    return top_of(parent, content.area.front().node);
  }

  // The node a content's tabs come from, which names what it holds, as graph under the
  // find bar its room goes to first.
  std::string_view tabs_name(const Content &content) const {
    return top_of(parent, content.tabs.node);
  }

  // Whether the docking part added the content a node is in, as the manifest writes no
  // such node.
  bool added(std::string_view node) const {
    return not_written(parent_of(node));
  }

  // Whether another graph or terminal of its desk stays as this one goes, so its x takes
  // it rather than hiding its panel: each is a tab like the others, the one its desk's
  // lines added too, and the last hides. Told by the port handing its chain on, as the
  // view chains them, so one a line of this frame added counts (V08).
  bool spare(const VP::View &view, std::string_view node, std::string_view port) const {
    if (!owns(node) || !connection_from(view, node, port))
      return false;
    const std::vector<std::string> members =
        chain_to(view, chain_head(view, std::string(node), port));
    return std::ranges::count_if(members,
                                 [&](const std::string &each) { return owns(each); }) > 1;
  }

  // The graph whose tabs a panel's content hands on; none for none.
  const VP_VIEW::Graph *graph_of(const Content &content) const {
    return picked(graphs, [&](const VP_VIEW::Graph *graph) {
      return graph->name() == content.tabs.node;
    });
  }

  // The terminal that runs a graph's lines (shared/Links.h), or the terminal named
  // itself, by its node; empty for none.
  std::string terminal_of(std::string_view graph) const {
    if (const VP_VIEW::Terminal *const named =
            picked(terminals, [&](const VP_VIEW::Terminal *terminal) {
              return terminal->name() == graph;
            }))
      return named->name();
    const VP_VIEW::Terminal *const paired =
        terminals ? terminal_paired(*terminals, graph) : nullptr;
    return paired ? paired->name() : std::string();
  }
};

} // namespace
