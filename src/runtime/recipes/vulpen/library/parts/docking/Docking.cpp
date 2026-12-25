// The docking part's operator. It runs past 1000 lines (CPP12), as a class in the unnamed
// namespace, so that two copies of the part never clash, keeps its methods to one file:
// the panels' moves, hides, stacks and editors all read the docks it seats. What reads a
// view alone is Docks.h's and Places.h's; what a line may read of the docking, Desk.h's.
#include "contracts/Dockings.h"
#include "contracts/Editors.h"
#include "contracts/Font.h"
#include "contracts/Graphs.h"
#include "contracts/Item.h"
#include "contracts/Place.h"
#include "contracts/Rect.h"
#include "contracts/Seats.h"
#include "contracts/Terminals.h"
#include "contracts/Typed.h"
#include "Desk.h"
#include "Docks.h"
#include "Edit.h"
#include "Kept.h"
#include "List.h"
#include "Places.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Chains.h"
#include "shared/Connections.h"
#include "shared/Halves.h"
#include "shared/Panels.h"
#include "shared/Presented.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Then they willingly received him into the ship: and immediately the ship was at the
// land whither they went." John 6:21

// Where a panel's strip, and a dock's split, take the font's metrics.
constexpr std::string_view font_port = "font";
// What lists the panels of a kind the desk shown holds several of, as the menubar's
// button for them sends it.
constexpr std::string_view list_usage = "panel list";
// The previews drawing pins a move added, in an output panel of their own, as a pin's
// tab dragged out goes into, named for the output panel's kind; and the half of the
// switch the desk's own pins stand in that shows the project.
constexpr std::string_view previews_recipe = "previews";
constexpr std::string_view previews_port = "previews";
constexpr std::string_view project_half = "first";
// The port an editor's text nodes chain by, the editors they hand on, as the text part
// names it; the one taking the editors before is Chains.h's.
constexpr std::string_view editors_port = "editors";
// So too a graph's and a terminal's, and the port a graph hands where it is to the
// terminal whose prompt shows it, which pairs them.
constexpr std::string_view graphs_port = "graphs";
constexpr std::string_view terminals_port = "terminals";
constexpr std::string_view place_port = "place";
// And a docking's, as a desk each holds one: the last of their chain answers the panel
// commands.
constexpr std::string_view dockings_port = "dockings";
// The most graphs a desk seats, or a view without desks, as splits add them: a few
// compare, more crowd.
constexpr std::size_t most_graphs = 10;
// So too the terminals, as splits and chats moved out add them.
constexpr std::size_t most_terminals = 10;
// The param naming the conversation a terminal's own tab talks in, which goes with it.
constexpr std::string_view own_param = "own";

using VP_VIEW::Seated;

// A dock's split as the docks lay it out: where its area is, the whole its ratio counts
// in, a desk's room, or its area, its axis and its ratio, and so its seam, which a drag
// moves.
struct Seam {
  std::string split;
  VP_VIEW::Rect area{};
  VP_VIEW::Rect whole{};
  glm::length_t along = 0;
  float ratio = 0.0f;
  bool counts_whole = false; // its whole connected
};

// A kind of panel and the buttons of those of it, as the menubar shows them.
using Kinds = std::vector<std::pair<std::string, VP_VIEW::Items>>;

// Moves, hides, shows and maximizes the panels of its own view, each as edits of the
// docks that seat them in the view's manifest: one log group, which a save keeps and a
// replay rebuilds (V08). It finds where each panel and its strip show, from its area,
// which its host also hands the outermost dock. A docking inside a node inside the
// view's top node, as a desk's, which lines add with its panels, seats the panels inside
// that node, which it names them from; what adds that node brings them back, as a desk's
// desk.log does. Dockings chain as graphs do, one a desk: the last registers the panel
// commands and hands each line to the docking seating the panel it names, or for a kind
// or none, to the one holding the keys, and its buttons are theirs. It hands out its
// seats (RV11): a docking-pointer part follows the pointer over them and sends what a
// press or drag changes as a person's line, so undo takes each back as one step, while a
// maximize, which hides the others only for a while, stays a plain line, as where a
// person looks; and a docking-marks part draws what marks them. Of the pointer it
// follows itself only a seam held, which moves its panels as it goes, and a press, which
// shuts its list.
class Docking final : public VP::Operator, public VP_VIEW::Docking {
  void bind(VP::Bind &node) override {
    ++_desk.binds;
    const std::string name = node.name();
    const VP::View &view = node.view();
    // The dockings before it come through its before, and it hands them on with itself;
    // the last, whose dockings no docking's before takes, registers the commands.
    _head = chain_next(view, name, dockings_port).empty();
    _before = connected(view, name, before_port)
                  ? &node.input<VP_VIEW::Dockings>(before_port)
                  : nullptr;
    _dockings = &node.output<VP_VIEW::Dockings>(dockings_port);
    *_dockings = _before ? *_before : VP_VIEW::Dockings{};
    _dockings->push_back(this);
    _desk.editors = connected(view, name, editors_port)
                        ? &node.input<VP_VIEW::Editors>(editors_port)
                        : nullptr;
    _desk.graphs = connected(view, name, graphs_port)
                       ? &node.input<VP_VIEW::Graphs>(graphs_port)
                       : nullptr;
    _desk.terminals = connected(view, name, terminals_port)
                          ? &node.input<VP_VIEW::Terminals>(terminals_port)
                          : nullptr;
    _desk.typed = connected(view, name, typed_port)
                      ? &node.input<VP_VIEW::Typed>(typed_port)
                      : nullptr;
    if (_head)
      register_commands(node);
    _manifest = view.file.string();
    _manifest_file = node.file(_manifest);
    _buttons = &node.output<VP_VIEW::Items>("buttons");
    _list.bind(node.output<VP_VIEW::Items>("list"));
    _desk.docking = node.name();
    _desk.parent = parent_of(_desk.docking);
    _desk.view_name = node.view_name();
    // Its own panels, nested, are those the node it sits in held as it first bound, as
    // the lines adding them left them, which no manifest holds; the view as it runs is
    // in the form the file port hands a manifest in. A rebind later keeps them.
    if (_desk.nested() && !_desk.manifest)
      _desk.manifest = inside_of(view, _desk.parent);
    if (_desk.nested() && node.sets(copies_param))
      for (const std::string &copy : split_names(node.param<std::string>(copies_param))) {
        const std::string named = std::format("{}.{}", _desk.parent, copy);
        std::erase_if(_desk.manifest->nodes,
                      [&](const VP::Node &held) { return VP::within(held.name, named); });
      }
    // Read by the lines, in the view as the lines before them left it (Kept.h).
    node.sets(maximized_param);
    node.sets(seated_param);
    if (node.sets(places_param))
      places_of(node.param<std::string>(places_param));
    _desk.every_kind = node.sets(kinds_param)
                           ? split_names(node.param<std::string>(kinds_param))
                           : std::vector<std::string>();
    follow_panels(view,
                  node.sets(panels_param)
                      ? split_names(node.param<std::string>(panels_param))
                      : _desk.every_kind);
    _area = &node.input<VP_VIEW::Rect>("area");
    _desk.font = &node.input<VP_VIEW::Metrics>(font_port);
    _seats = &node.output<VP_VIEW::Seats>("seats"); // which its next cook lays out
    _laid_out.reset(); // a rebuild may have moved every panel
    _swept = false;    // and changed what a deck holds
    _slid.reset();     // its ratio set, as the drag let go of it sent it
    _framed_for.reset();
  }

  // The panel commands, which only the last of the dockings registers, for every docking
  // it was handed and itself.
  void register_commands(VP::Bind &node) {
    _move = node.command("panel move <node> <node> <value> [<value>]",
                         "moves a panel beside another, at its left, right, top or "
                         "bottom, or beside a dock, every panel it seats, in a quarter "
                         "of its room, or merges it into one of its kind, middle, every "
                         "tab it holds going there: a terminal or pins a split added "
                         "hand theirs to the terminal or pins there and go, and any "
                         "other joins it in a stack; at an edge, of a panel holding "
                         "several, the one it shows, beside itself too, which splits it "
                         "in two; beside itself, a graph's panel splits off a copy of "
                         "the graph; of a terminal showing a conversation's tab, as ai "
                         "#3, that tab alone, into a panel "
                         "beside that holds conversations' tabs alone and closes once "
                         "it holds none, and of one showing its own tab a terminal "
                         "more, which takes the keys, as cli new adds one; of an "
                         "output panel showing a pin, that pin, into one of its own "
                         "beside; of a deck, the view it shows, which keeps its pane; "
                         "beside itself, an output panel showing its project alone, or "
                         "its one pin, gets an empty one beside it, which graph pin "
                         "fills; into its own middle, as its plus, a panel gets a new "
                         "tab: a graph's a copy, a terminal's a new conversation's, as "
                         "ai /new starts one, an "
                         "editor's a file with no name yet, an "
                         "output panel empty pins; given a node a panel holds, as a "
                         "desk, moves that node, out of its stack too, shown or not, "
                         "and as the target, means that panel; a last word more than 0 "
                         "and less than 1 is the share of the room the one moved takes "
                         "beside, as hosted.log's lines give a desk's");
    _lines = node.command("panel lines <node>",
                          "answers the panel move lines that put what the panels beside "
                          "a panel hold where it is now, from that panel holding it all, "
                          "naming only what they hold, as hosted.log keeps the desks "
                          "beside each other for the next start; given a node a panel "
                          "holds, as a desk, means that panel and keeps that node where "
                          "it is; one saying so when nothing is beside it");
    _grab = node.command("panel move grab <node>",
                         "the pointer takes the node a panel holds while the left button "
                         "is held, as a project tab dragged off the menubar gives it its "
                         "desk: letting go moves the node where a drag drops a panel; "
                         "answers nothing, as a drag sends it");
    _hide = node.command("panel hide <node>",
                         "gives a panel no room, its dock hiding its half, or the "
                         "dock's own hiding the dock when nothing beside it shows, each "
                         "keeping its ratio, so the panel comes back as large, after a "
                         "restart too; given a node a "
                         "panel holds, as a tab's x names it, takes that tab: a "
                         "terminal's own tab leaves its strip while conversations' tabs "
                         "stay beside it, a graph or a terminal goes while another of "
                         "its desk stays, and pins a plus added beside others go; else "
                         "the panel holding it hides, but for a desk, which panel move "
                         "moves and view switch shows; what a panel holds lives on "
                         "hidden, changes and all, so panel show brings it back as it "
                         "was");
    _close = node.command("panel close <node>",
                          "lets a graph or a terminal go, alone, while another of its "
                          "desk stays, or a copy a split or a plus added, an editor's "
                          "handing its files on, changes and all; given a panel its "
                          "desk's lines add holding the last of its kind, lets the kind "
                          "go from its desk, every panel of the kind with its nodes and "
                          "copies, so they cost nothing, as a desk come without it, "
                          "panel show of it, or its button, bringing the kind back from "
                          "the desk's lines; a node named never takes its kind; not "
                          "while an editor of the kind holds changes");
    _close_force = node.command("panel close force <node>",
                                "lets a kind go as panel close does, dropping the "
                                "changes its editors hold");
    _show = node.command(
        "panel show <node>",
        "gives a panel hidden its room again, at the ratios its docks "
        "kept, or halved where one kept none; given a node a panel holds, as "
        "ide.desks.cli.output, or one handing it a port, as "
        "ide.desks.cli.preview-file, the panel holding it now, its tab "
        "in front, but for a desk, which view switch shows; a panel of a "
        "kind its desk came without, back from the desk's lines");
    _maximize = node.command("panel maximize <node>",
                             "gives a panel the docks' whole room, the others none, or, "
                             "given it already, the others the room they had; a "
                             "panel of a kind its desk let go, back from the desk's "
                             "lines, which a second maximize gives the room");
    _focus =
        node.command("panel focus <value>",
                     "gives the keys to a panel of a kind, as its button names it "
                     "without a number, terminal, graph, editor or output, or to "
                     "the panel named, showing it if it hides, or the panel holding "
                     "a node named, as a terminal's own tab names its own; again, to "
                     "the next of that kind, so a key bound to it goes round them; a "
                     "terminal shows its own tab, and again its next tab, a "
                     "conversation's, before the next terminal; a kind its desk came "
                     "without comes back");
    _list_command =
        node.command("panel list <value>",
                     "lists the panels of a kind the desk shown holds several of, as "
                     "terminal, a graph or a terminal named for where it is, as "
                     "terminal - wave, below the menubar where the pointer is, as the "
                     "pointer "
                     "coming onto that kind's button lists them: a press on one shows "
                     "or hides it, as its own button would, and a press anywhere, or "
                     "the pointer going away, shuts the list");
  }

  // The kinds its panels param names, all its kinds param does while it names none: a
  // kind gained since the bind before shows once a panel of it is seated, and the nodes
  // that come inside its node, at that bind or the next, as the lines adding the kind
  // back add them, are its own, as those its desk came with, not ones it added.
  void follow_panels(const VP::View &view, std::vector<std::string> panels) {
    if (_desk.binds > 1)
      for (const std::string &kind : panels)
        if (std::ranges::find(_panels, kind) == _panels.end()) {
          if (std::ranges::find(_desk.gained, kind) == _desk.gained.end())
            _desk.gained.push_back(kind);
          // No node comes for one whose panels stand, as a show right after its close
          // kept them (F-402).
          if (_desk.left_out(view, kind))
            _gaining = 2;
        }
    _panels = std::move(panels);
    if (!_desk.nested() || !_desk.manifest)
      return;
    const std::string own = _desk.parent + ".";
    std::vector<std::string> inside;
    for (const VP::Node &node : view.nodes)
      if (node.name.starts_with(own))
        inside.push_back(node.name);
    if (_gaining > 0 && take_new(view, inside))
      _gaining = 0;
    else if (_gaining > 0)
      --_gaining;
    _inside = std::move(inside);
  }

  // The nodes inside its node new since the bind before join its own, and its own
  // connections are each reaching a node inside its node now; whether any came.
  bool take_new(const VP::View &view, std::span<const std::string> inside) {
    bool taken = false;
    for (const std::string &name : inside)
      if (std::ranges::find(_inside, name) == _inside.end() && !_desk.in_manifest(name)) {
        _desk.manifest->nodes.push_back(*node_in(view, name));
        taken = true;
      }
    if (taken)
      _desk.manifest->connections = inside_of(view, _desk.parent).connections;
    return taken;
  }

  void cook(VP::Cook &frame) override {
    ++_cooks;
    const glm::uvec2 cell = _desk.font->font.cell;
    if (_area->extent.x > 0 && _area->extent.y > 0) {
      _desk.docks_area = *_area;
      // As the lines so far left the view, which the frame may run only after: of the
      // panels a fit waited for, those a later line hid again or took away are left out,
      // so no seam moves for them, and the rest answer the last line that asked, at once
      // (fit, F-366). Whatever waited is taken here, so none of it meets a later fit.
      Fitting due = std::exchange(_later.due, {});
      const VP::Asked asked = std::exchange(_later.asked, {});
      if (const VP::View *written = frame.view(_desk.view_name);
          written && !due.panels.empty()) {
        const auto gone = [&](const std::string &panel) {
          const std::string bar = panel + std::string(bar_node);
          return !seating_of(*written, bar) || hidden(*written, bar);
        };
        std::erase_if(due.panels, gone);
        std::vector<std::string> lines;
        if (!due.panels.empty())
          for (const auto &[split, ratio] : _desk.fitted(*written, due))
            lines.push_back(std::format(
                "{}: param set {} ratio {:.3f}", _desk.view_name, split, ratio));
        if (!lines.empty())
          frame.commands().send_answering(asked, lines);
      }
    }
    if (const Laid laid{_area->offset, _area->extent, cell}; _laid_out != laid) {
      _laid_out = laid;
      seat_all(frame.view(), cell);
      find_divider(frame.view(), cell);
      read_manifest(frame);
      follow_shown(frame);
      give_empty_none(frame);
      show_gained(frame);
    }
    if (_head) {
      hand_buttons();
      // Before this frame's press, which the list's hit takes first.
      _list.follow(cell, _pointer, _cooks);
    }
    for (const VP::Event &event : frame.input().events())
      follow(frame, event, cell);
    // The focus a docking part first finds, after a start or a rebuild of it, is where
    // the desk's replay left it: recorded only, so no terminal's own tab is shown for it.
    // A focus that moves afterwards is a person's, and its terminal shows its own tab.
    if (_desk.typed && _desk.typed->focus != _focus_seen) {
      const bool moved = _focus_known;
      _focus_known = true;
      _focus_seen = _desk.typed->focus;
      if (moved)
        front_terminal(frame);
    }
    if (_later.showing && _desk.binds > _later.showing->binds)
      frame.commands().send(std::exchange(_later.showing, std::nullopt)->line);
    if (_later.fronting && _desk.typed && _desk.typed->focus != _later.fronting->from) {
      if (_desk.typed->focus == _later.fronting->reader)
        frame.commands().send(_later.fronting->line);
      _later.fronting.reset();
    }
    sweep(frame);
    hand_out(frame, cell);
  }

  // A panel whose content the docking part added, an editor or a deck, goes once that
  // content held a tab and holds none, as its last file closed or its last view closed or
  // left, by panel hide, which takes it: the last tab closed closes the panel; a deck
  // brought back holding none of the projects it held, as they came back not, goes too.
  // The manifest's own editor and deck hide so, while each is all its panel holds, the
  // deck once a preview beside it holds no file either. A file an editor comes to show,
  // opened rather than left by a close, shows its panel again, as a person who opens a
  // file looks at it. An editor's files are read each frame, without allocating; a
  // deck's views and a preview's file change only with an edit, so they are read after
  // a rebuild. Never while its own node goes, as with its desk as its project closes,
  // whose editor's files go to another desk: what it would hide goes with it.
  void sweep(VP::Cook &frame) {
    const VP::View *const now = frame.view(_desk.view_name);
    if (!_desk.manifest || !now ||
        std::ranges::none_of(now->nodes,
                             [&](const VP::Node &n) { return n.name == _desk.docking; }))
      return;
    if (_desk.editors)
      for (const VP_VIEW::Editor *editor : *_desk.editors) {
        if (!_desk.owns(editor->name()))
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
        const VP::View *const current = frame.view(_desk.view_name);
        if (emptied && current && node_in(*current, parent_of(editor->name())) &&
            (editor != _desk.editors->back() || alone(frame.view(), editor->name())))
          hide_holding(frame, editor->name());
        else if (opened)
          frame.commands().send(
              std::format("{}: panel show {}", _desk.view_name, editor->name()));
      }
    // A terminal holding conversations' tabs alone closes as its last tab goes, closed,
    // moved back or gone on in another desk, nothing of it being left to show, while
    // another terminal of its desk stays; the last shows its own tab again.
    if (_desk.terminals)
      for (const VP_VIEW::Terminal *terminal : *_desk.terminals) {
        if (!_desk.owns(terminal->name()))
          continue;
        // Read again: a send above, for an editor or a terminal, replaced the view.
        const VP::View *const current = frame.view(_desk.view_name);
        const bool holding = current && !terminal->chats_in(*current).empty();
        if (std::exchange(_terminals_seen[terminal->name()], holding) && !holding &&
            current && holds_chats_alone(*current, *terminal))
          frame.commands().send(
              _desk.spare(*current, terminal->name(), terminals_port)
                  ? std::format("{}: panel close {}", _desk.view_name, terminal->name())
                  : std::format("{}: param set {} {} {}",
                                _desk.view_name,
                                terminal->name(),
                                on_param,
                                on_window));
      }
    if (!std::exchange(_swept, true)) {
      forget_gone(frame.view());
      fold_emptied(frame);
      std::vector<std::string> emptied;
      std::vector<std::string> unpinned;
      std::vector<std::string> previewed;
      for (const VP::Node &node : frame.view().nodes) {
        if (!_desk.owns(node.name))
          continue; // another docking's, as a desk's, which it sweeps
        // Pins of their own panel, which a move added, go once their last pin does; added
        // empty, as beside an output panel itself or by its plus, only once they held
        // one.
        if (node.recipe == pins_recipe && _desk.not_written(node.name)) {
          const bool holding = !param_value(node, holds_param).empty();
          if (std::exchange(_pins_seen[node.name], holding) && !holding)
            unpinned.push_back(node.name);
        }
        if (node.recipe != deck_recipe)
          continue;
        const bool own = _desk.in_manifest(node.name);
        const bool preview = own && previews(frame.view(), node.name);
        const bool holding =
            preview || !_desk.held(frame.view(), *frame.view(""), node.name).empty();
        const DeckSeen was = std::exchange(_decks_seen[node.name], {holding, preview});
        if ((!holding && was.holding && (!own || alone(frame.view(), node.name))) ||
            (!own && param_value(node, holds_param).empty()))
          emptied.push_back(node.name);
        else if (preview && !was.preview)
          previewed.push_back(node.name);
      }
      // Pins by their own name, as their tab's close mark names them: in a stack beside
      // the output's switch, as a plus adds them, they go alone, not the panel.
      for (const std::string &pins : unpinned)
        frame.commands().send(std::format("{}: panel hide {}", _desk.view_name, pins));
      for (const std::string &deck : emptied)
        hide_holding(frame, deck);
      for (const std::string &deck : previewed)
        frame.commands().send(std::format("{}: panel show {}", _desk.view_name, deck));
    }
  }

  // What a node held when last seen is forgotten once the node goes, so one a later line
  // adds under its name, as free_node gives the lowest free, starts unseen, not emptied.
  void forget_gone(const VP::View &view) {
    const auto gone = [&](const auto &seen) { return !node_in(view, seen.first); };
    std::erase_if(_pins_seen, gone);
    std::erase_if(_decks_seen, gone);
    std::erase_if(_terminals_seen, gone);
    std::erase_if(_editors_seen, gone);
  }

  // A stack one of whose halves holds nothing any more, as a desk's nodes went with its
  // project, folds: what the other half holds takes the stack's place, its room and its
  // tabs, as a stack in a stack's half does too. A half's room reaching only what went
  // is read as gone, so no fold names a node that went.
  void fold_emptied(VP::Cook &frame) {
    const VP::View &view = frame.view();
    std::vector<std::string> lines;
    for (const VP::Node &node : view.nodes) {
      if (node.recipe != stack_recipe || !_desk.owns(node.name))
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
        line += ' ' + to.text();
      lines.push_back(std::move(line));
      line = std::format("connect {} {}", tabs->name, staying.tabs.text());
      for (const VP::Endpoint &to : tabs->to)
        line += ' ' + to.text();
      lines.push_back(std::move(line));
    }
    for (const std::string &line : lines)
      frame.commands().send(std::format("{}: {}", _desk.view_name, line));
  }

  // panel hide of the panel whose content holds the node.
  void hide_holding(VP::Cook &frame, std::string_view node) {
    const auto holding = std::ranges::find_if(_desk.laid_out, [&](const Seated &seated) {
      return holds(frame.view(), seated.panel, node);
    });
    if (holding != _desk.laid_out.end())
      frame.commands().send(
          std::format("{}: panel hide {}", _desk.view_name, holding->panel));
  }

  // The view as its manifest writes it, which tells the manifest's panels from those
  // added since, read again once the manifest changed, as view save writes it, at the
  // first frame and as the panels change. Whether it could be read; a manifest with a
  // mistake is named.
  bool read_manifest(VP::Cook &frame) {
    if (const std::optional<std::string> mistake = read_written(frame.files()))
      frame.log(VP::Level::warn, *mistake);
    return _desk.manifest.has_value();
  }

  // The mistake that kept the manifest from reading; none once it read. A command reads
  // it too, as a line before the first frame comes before it. A nested docking's own
  // panels are read once, as it first binds.
  std::optional<std::string> read_written(VP::FilePort &files) {
    if (_desk.nested())
      return std::nullopt;
    const std::string_view text = files.text(_manifest_file);
    if (_desk.manifest && text == _written_text)
      return std::nullopt;
    try {
      _desk.manifest = files.manifest(_manifest);
      _written_text = text;
      return std::nullopt;
    } catch (const std::runtime_error &mistake) {
      _desk.manifest.reset();
      return mistake.what();
    }
  }

  // The bar its area is the rest of, when that bar parts its strip from the rest by a
  // seam, which a drag hides the bar by and shows it again: the seam, just above the
  // area, the bar's size now, in rows, and the size it showed at last, into its seats;
  // from the view as it runs, the bar's own node holding its params. The docking seating
  // the desks finds the menubar's, as its area is that bar's rest.
  void find_divider(const VP::View &view, glm::uvec2 cell) {
    VP_VIEW::Parting &parting = _seats->parting;
    parting = {};
    const VP::Connection *const root = feeding(view, _desk.docking);
    if (!root || root->from.port != rest_port || !root->from.node.ends_with(bar_node))
      return;
    const auto node = std::ranges::find(view.nodes, root->from.node, &VP::Node::name);
    if (node == view.nodes.end() || param_value(*node, "seam") != "yes")
      return;
    const std::string_view size = param_value(*node, "size");
    parting.rows = size.empty() ? 1u : number<std::uint32_t>(size);
    if (parting.rows != 0)
      _shown_size = parting.rows;
    parting.shown_rows = _shown_size;
    parting.bar = root->from.node;
    parting.seam = {
        .offset = _area->offset - glm::ivec2(0, seam_width),
        .extent = {_area->extent.x,
                   _area->extent.x == 0 ? 0u : static_cast<std::uint32_t>(seam_width)}};
    parting.strip = strip_length(parting.rows, cell);
    parting.shown = strip_length(_shown_size, cell);
  }

  // What the node following the pointer and the one drawing over its panels read beside
  // its seats and the seams between them, which seat_all hands out as it lays them out,
  // and the seam above the area, which find_divider does: the area and the cell, the
  // panel holding the node in focus, whether its list shows, the node a line gave the
  // pointer, and how often it cooked (RV11).
  void hand_out(VP::Cook &frame, glm::uvec2 cell) {
    _seats->area = *_area;
    _seats->cell = cell;
    _seats->framed = focused(frame.view());
    _seats->listing = _list.shows();
    _seats->grab = _given;
    _seats->cooks = _cooks;
  }

  // From the dock its room's connection hands the same Rect, the outermost, as far down
  // as docks go; then the buttons, in the order the view lists the panels, as they
  // changed.
  void seat_all(const VP::View &view, glm::uvec2 cell) {
    _desk.laid_out.clear();
    _seams.clear();
    _framed_for.reset();
    _seats->outermost.clear();
    VP_VIEW::Rect area = *_area;
    if (const VP::Connection *const root = _desk.room_of(view, &area, cell))
      for (const VP::Endpoint &to : root->to)
        if (to.node != _desk.docking) {
          if (to.port == area_port && to.node.ends_with(split_node))
            _seats->outermost = seated_by(to.node);
          seat(view, to, area, cell);
        }
    std::ranges::stable_sort(_desk.laid_out, {}, &Seated::listed);
    _seats->seated = _desk.laid_out;
    _seats->seams.clear();
    for (const Seam &each : _seams)
      _seats->seams.push_back(halves(each.area, each.whole, each.along, each.ratio).seam);
    write_buttons(view);
  }

  // A button a kind of panel, in the order its kinds param names them, lit while one of
  // them shows, only as they change, so a frame allocates nothing for them (CPP10). One
  // panel of a kind is its own button; several are one named for their kind alone, as
  // terminal, whose press lists them (panel list), each by where it is, and a second
  // press shuts them. The last of the dockings hands on those of the one whose panels
  // show, which its cook finds.
  void write_buttons(const VP::View &view) {
    Kinds kinds = kinds_of(view);
    VP_VIEW::Items buttons;
    _listed.clear();
    _held_by.clear();
    for (const Seated &seated : _desk.laid_out)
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
    if (buttons != _own_buttons)
      _own_buttons = std::move(buttons);
    if (!_head && _own_buttons != *_buttons)
      *_buttons = _own_buttons;
  }

  // Its panels' buttons by kind, and a button each kind its desk left out, which adds
  // it back, in the order its kinds param names them.
  Kinds kinds_of(const VP::View &view) const {
    Kinds kinds;
    for (const Seated &seated : _desk.laid_out) {
      if (seated.bare)
        continue;
      const std::string_view kind = kind_of(seated.panel);
      auto group = std::ranges::find(kinds, kind, &Kinds::value_type::first);
      if (group == kinds.end())
        group = kinds.insert(kinds.end(), {std::string(kind), {}});
      group->second.push_back(button_of(view, seated));
    }
    for (const std::string &kind : _desk.every_kind)
      // A press runs its line as typed, in the view the desk shown is for, so the line
      // names the docking's own view, as send does.
      if (left_out(kind))
        kinds.push_back(
            {kind,
             {{.label = kind,
               .command = std::format(
                   "{}: {}", _desk.view_name, _desk.adding(_panels, kind))}}});
    std::ranges::stable_sort(kinds, {}, [&](const auto &group) {
      return std::ranges::find(_desk.every_kind, group.first) - _desk.every_kind.begin();
    });
    return kinds;
  }

  // A panel's button, lit while it shows, whose press hides it or brings it back. A
  // panel with no strip has none: it is what it holds, which shows and hides by its own,
  // as the desks by their tabs. A terminal holding conversations' tabs alone is named for
  // them, as ai #3, not as a terminal.
  VP_VIEW::Item button_of(const VP::View &view, const Seated &seated) const {
    std::string_view label = short_name(seated.panel);
    if (label.ends_with(panel_suffix))
      label.remove_suffix(panel_suffix.size());
    const std::optional<Content> held = content_of(view, seated.panel);
    const VP_VIEW::Terminal *const terminal = held ? _desk.terminal_in(*held) : nullptr;
    const std::vector<std::string> chats = terminal && holds_chats_alone(view, *terminal)
                                               ? chats_held(view, *terminal)
                                               : std::vector<std::string>();
    const bool shows = seated.area.extent.x != 0 && seated.area.extent.y != 0;
    return {.label =
                !chats.empty()
                    ? std::format("{}{}",
                                  terminal->chat_line(number<std::size_t>(chats.front())),
                                  chats.size() > 1 ? std::format(" +{}", chats.size() - 1)
                                                   : std::string())
                    : std::string(label),
            .command = std::format("panel {} {}", shows ? "hide" : "show", seated.panel),
            .current = shows,
            .menu = closes(seated) ? std::format("menu panel for {}", seated.panel)
                                   : std::string()};
  }

  // A kind's panels, as its button's press lists them: a graph named for where it is as
  // it lists, as graph - probe, as its own tab names its place, which a cd moves while
  // its panel stays; a terminal, and any other, as its button reads.
  VP_VIEW::Items listed(std::string_view kind) const override {
    const auto found = std::ranges::find(_listed, kind, &Kinds::value_type::first);
    if (found == _listed.end())
      return {};
    VP_VIEW::Items items = found->second;
    for (VP_VIEW::Item &item : items) {
      const std::string_view panel =
          std::string_view(item.command).substr(item.command.rfind(' ') + 1);
      if (const std::string where = where_of(panel);
          !where.empty() && item.label.starts_with(kind))
        item.label = std::format("{} - {}", kind, where);
    }
    return items;
  }

  // The last folder of the place a panel's graph shows; empty for none, as at the top of
  // the start view, which names no folder, and for a terminal, whose folder is its own.
  std::string where_of(std::string_view panel) const {
    const auto held = _held_by.find(panel);
    if (held == _held_by.end() || !_desk.graphs)
      return {};
    const std::string_view node = held->second;
    for (const VP_VIEW::Graph *const graph : *_desk.graphs)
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
  bool closes(const Seated &seated) const {
    return _desk.nested() &&
           std::ranges::any_of(_desk.every_kind, [&](const std::string &kind) {
             return has_kind(seated.kind, kind);
           });
  }

  // Whether its kinds param lists a kind no panel seated holds, as its desk left it out.
  bool left_out(std::string_view kind) const {
    return std::ranges::find(_desk.every_kind, kind) != _desk.every_kind.end() &&
           std::ranges::none_of(_desk.laid_out, [&](const Seated &seated) {
             return has_kind(seated.kind, kind);
           });
  }

  // A dock's half that seats no panel, as its desk left one out, gets no room, its other
  // half all of it, as a hide gives it, its ratio kept for a panel coming back there.
  // Only with kinds listed, whose desk may leave one out. Read in the view as the changes
  // so far left it, which the line acts on, each line replacing it: a desk laid anew this
  // frame under the same names, as the desks part lays one its kept file left in error,
  // seats what the view as this frame runs it did not.
  void give_empty_none(VP::Cook &frame) {
    if (_desk.every_kind.empty())
      return;
    for (const Seam &seam : _seams) {
      const VP::View *const now = frame.view(_desk.view_name);
      if (!now)
        return;
      const bool first = seats(*now, seam.split, half_ports[0]);
      const std::size_t empty = first ? 1 : 0;
      if (first == seats(*now, seam.split, half_ports[1]) ||
          Seating{.ratio = cut_written(*now, seam.split)->ratio}.gives_none(empty))
        continue;
      frame.commands().send(
          std::format("{}: {}", _desk.view_name, _desk.hides_line(seam.split, empty)));
    }
  }

  // A kind its panels param gained shows once a panel of it is seated, as lines adding it
  // back seat it where it hid, its dock giving it none.
  void show_gained(VP::Cook &frame) {
    for (auto kind = _desk.gained.begin(); kind != _desk.gained.end();) {
      bool seated = false;
      for (const Seated &each : _desk.laid_out)
        if (has_kind(each.kind, *kind)) {
          seated = true;
          if (each.area.extent.x == 0 || each.area.extent.y == 0)
            frame.commands().send(
                std::format("{}: panel show {}", _desk.view_name, each.panel));
        }
      // Its place taken meanwhile, its lines leave it out of any: panel show finds one.
      if (const VP::View *const now = seated ? nullptr : frame.view(_desk.view_name))
        for (const VP::Node &node : now->nodes)
          if (_desk.unseated(*now, node.name) && kind_of(node.name) == *kind) {
            frame.commands().send(
                std::format("{}: panel show {}", _desk.view_name, node.name));
            seated = true;
            break; // the line replaced the view
          }
      kind = seated ? _desk.gained.erase(kind) : std::next(kind);
    }
  }

  // A dock hides neither half, at the ratio it kept, or at one given.
  void show_both(Edit &edit,
                 const std::string &split,
                 std::optional<float> given = std::nullopt) {
    const VP::View &view = edit.view();
    const float kept = cut_written(view, split)->kept;
    const float ratio = given ? *given : edit.desk.kept_ratio(view, split);
    const bool hides = !held_param(view, split, hides_param).empty();
    if (hides)
      send(edit, std::format("param unset {} {}", split, hides_param));
    if (ratio != kept)
      send(edit, std::format("param set {} ratio {}", split, ratio));
  }

  // A param of its own holds the text, in the step of the line at hand; none unsets it.
  // Nothing is sent where it holds that already.
  void keep(Edit &edit, std::string_view param, const std::string &text) {
    if (text == held_param(edit.view(), edit.desk.docking, param))
      return;
    send(edit,
         text.empty()
             ? std::format("param unset {} {}", edit.desk.docking, param)
             : std::format("param set {} {} {}", edit.desk.docking, param, text));
  }

  // A line leaves its params saying what is so still, and finds them so, whatever a
  // person's hand did between: a show of another panel or a typed line gives some room
  // back without a second maximize, and once no dock it hid a half of hides one, the
  // maximize has ended; and a panel that shows, or is gone, needs no old place.
  void keep_current(Edit &edit) {
    const VP::View &view = edit.view();
    const std::string holds =
        docks_named(edit.desk.docking, maximized_in(view, edit.desk.docking));
    const std::string seated =
        docks_named(edit.desk.docking, seated_in(view, edit.desk.docking));
    std::vector<OldPlace> places = places_in(view, edit.desk.docking);
    std::erase_if(places, [&](const OldPlace &old) {
      const std::string bar = old.panel + std::string(bar_node);
      return !seating_of(view, bar) || !hidden(view, bar);
    });
    keep(edit, maximized_param, holds);
    keep(edit, seated_param, seated);
    keep(edit, places_param, places_named(edit.desk.docking, places));
  }

  // The maximize ends, its docks and those seated in its room free of it.
  void end_maximize(Edit &edit) {
    keep(edit, maximized_param, {});
    keep(edit, seated_param, {});
  }

  // The dock seating a panel a move or a split seated, in the room a maximize holds or
  // not, a share of that room or of the whole, so that maximize's end moves it or leaves
  // it: read once keep_outermost named the docks as they stay, as that may swap the one
  // seating the panel with the outermost (F-366).
  void hold_seated(Edit &edit, const std::string &panel, bool held) {
    const VP::View &view = edit.view();
    const std::optional<Seating> seating =
        seating_of(view, panel + std::string(bar_node));
    if (!seating)
      return;
    std::vector<std::string> seated = seated_in(view, edit.desk.docking);
    std::erase(seated, seating->split);
    if (held)
      seated.push_back(seating->split);
    keep(edit, seated_param, docks_named(edit.desk.docking, seated));
  }

  // After a line gave a maximize's room back, or took it again, by some docks or all,
  // each dock seated in the room while it held moves from the place it had to the same
  // share of the one it has now: in the room as it is while the maximize holds, else once
  // every panel shows; with it the seams, those hidden too, and kept places inside along
  // its axis, so a split made there keeps its halves' shares. One inside another that
  // moves along that axis moves with it. No other seam moves, as none other is a share of
  // the room (F-366). In before, where the line read each seam, a seam moved lay where it
  // moves to, so no push takes it for a divider dragged into a panel's room.
  void rescale_held(Edit &edit,
                    const std::vector<HeldDock> &docks,
                    bool holds,
                    Spots *before) {
    if (docks.empty())
      return;
    const VP::View &view = edit.view();
    std::vector<std::pair<float, float>> now;
    for (const HeldDock &dock : docks)
      now.push_back(edit.desk.shown_place(view, dock.split, dock.along, holds));
    const auto moves = [&](std::size_t at) {
      return now[at] != docks[at].was && seating_of(view, docks[at].split);
    };
    const auto inside_moving = [&](std::size_t at) {
      for (std::optional<Seating> up = seating_of(view, docks[at].split); up;
           up = seating_of(view, up->split))
        for (std::size_t other = 0; other < docks.size(); ++other)
          if (other != at && docks[other].split == up->split &&
              docks[other].along == docks[at].along && moves(other))
            return true;
      return false;
    };
    std::vector<OldPlace> places = places_in(view, edit.desk.docking);
    std::vector<std::pair<std::string, float>> lines;
    for (std::size_t at = 0; at < docks.size(); ++at) {
      const auto [split, along, was] = docks[at];
      if (!moves(at) || inside_moving(at) || was.second <= was.first)
        continue;
      Rescale rescale{.along = along, .was = was, .now = now[at]};
      rescaled(view, split, rescale);
      if (before)
        for (const auto &[moved, ratio] : rescale.shown)
          if (const auto spot = std::ranges::find(*before, moved, &Spot::split);
              spot != before->end())
            spot->at = ratio;
      std::ranges::move(rescale.shown, std::back_inserter(lines));
      std::ranges::move(rescale.kept, std::back_inserter(lines));
      for (OldPlace &old : places)
        if (std::ranges::find(rescale.panels, old.panel) != rescale.panels.end())
          old.spans[along] = {rescale.moved(old.spans[along].first),
                              rescale.moved(old.spans[along].second)};
    }
    for (const auto &[split, ratio] : lines)
      send(edit, std::format("param set {} ratio {:.3f}", split, ratio));
    keep(edit, places_param, places_named(edit.desk.docking, places));
  }

  // The buttons of the docking a kind's line goes to, as the last hands them on.
  void hand_buttons() {
    const VP_VIEW::Items &shown = docking_for({}).buttons();
    if (shown != *_buttons)
      *_buttons = shown;
  }

  void seat(const VP::View &view,
            const VP::Endpoint &end,
            const VP_VIEW::Rect &area,
            glm::uvec2 cell) {
    const auto node = std::ranges::find(view.nodes, end.node, &VP::Node::name);
    if (node == view.nodes.end() || end.port != area_port)
      return;
    if (end.node.ends_with(split_node)) {
      const Cut cut = cut_of(view, end.node).value_or(Cut{});
      const glm::length_t along = cut.along;
      const float ratio = _slid && _slid->split == end.node ? _slid->ratio : cut.ratio;
      // The whole a desk's docks count in is its room, which its own area is too.
      const bool counts = connected(view, end.node, whole_port);
      _seams.push_back({.split = end.node,
                        .area = area,
                        .whole = counts ? *_area : area,
                        .along = along,
                        .ratio = ratio,
                        .counts_whole = counts});
      const Halves split = halves(area, _seams.back().whole, along, ratio);
      for (const VP::Connection &connection : view.connections)
        if (connection.from.node == end.node && connection.from.port != "rects")
          for (const VP::Endpoint &to : connection.to)
            seat(view,
                 to,
                 connection.from.port == half_ports[0] ? split.first : split.second,
                 cell);
    } else if (end.node.ends_with(bar_node)) {
      const auto rows = number<std::uint32_t>(param_value(*node, "size"));
      VP_VIEW::Rect strip = area;
      strip.extent.y = bar_length(rows, cell.y, area.extent.y);
      const std::string_view panel =
          std::string_view(end.node).substr(0, end.node.size() - bar_node.size());
      const bool adds = _desk.adds_tab(view, panel);
      _desk.laid_out.push_back(
          {.panel = std::string(panel),
           .area = area,
           .strip = strip,
           .close = close_of(strip, cell),
           .plus = plus_of(strip, cell, adds),
           .listed = static_cast<std::size_t>(node - view.nodes.begin()),
           .kind = VP::joined(_desk.kinds_of(view, panel)),
           .adds = adds,
           .bare = rows == 0});
    }
  }

  // What of the pointer the docking part follows itself, the rest being the
  // docking-pointer part's, which sends it lines: a seam between panels pressed, which
  // its split's drag moves, moves the panels beside it as it goes, their strips and marks
  // with them, as the split works out its ratio, which it sets as it is let go; a press
  // while its list shows shuts that; and a press on a panel's strip finds what the node
  // following the pointer reads of that panel in its seats: what to give the keys, and
  // whether a move to its own edge splits it, as what the panel holds is then.
  void follow(VP::Cook &frame, const VP::Event &event, glm::uvec2 cell) {
    using On = VP_VIEW::Pressed::On;
    if (event.kind == VP::Event::Kind::pointer) {
      _pointer = event.at;
      if (_slid && _slid->held) {
        // As the split keeps it, so a desk beside another dragged shut keeps its way
        // back, which its project tab shows but gives no room, and a desk's seam stops
        // a cell short of the next, as the split reads the view.
        const Slid &slid = *_slid;
        const float at =
            ratio_at(slid.whole, slid.along, slid.ratio, _pointer[slid.along]);
        _slid->ratio =
            slid.counts_whole
                ? kept_beside(frame.view(),
                              slid.split,
                              slid.area,
                              slid.whole,
                              {.along = slid.along, .ratio = slid.ratio},
                              at,
                              cell[slid.along],
                              cut_of)
                : kept_open(at, slid.area.extent[slid.along], cell[slid.along]);
        seat_all(frame.view(), cell);
      }
    } else if (event.kind == VP::Event::Kind::button && event.down && _list.shows()) {
      // While the list shows, a press only shuts it, as a menu's does: a pick on it is
      // its hit's, and presses no mark, seam or strip of a panel under it.
      _list.pressed();
    } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
      _pressing = event.down;
      const VP_VIEW::Pressed pressed =
          event.down ? VP_VIEW::pressed(*_seats, _pointer) : VP_VIEW::Pressed{};
      if (!event.down && _slid) {
        _slid->held = false;
      } else if (pressed.on == On::seam) {
        _slid = Slid{_seams[pressed.at]};
      } else if (pressed.on == On::strip) {
        Seated &seated = _desk.laid_out[pressed.at];
        seated.reader = _desk.keys_for(frame.view(), seated.panel);
        seated.splits = _desk.splits(frame.view(), *frame.view(""), seated.panel);
        _seats->seated[pressed.at].reader = seated.reader;
        _seats->seated[pressed.at].splits = seated.splits;
      }
    }
  }

  // The panel shown whose content holds the node in focus, found again only as the focus
  // moves or the panels are seated anew, so a frame allocates nothing for it; none while
  // no node has the focus, or none of its host's typed reaches it.
  std::optional<std::size_t> focused(const VP::View &view) {
    if (!_desk.typed || (_framed_for && *_framed_for == _desk.typed->focus))
      return _framed;
    _framed_for = _desk.typed->focus;
    _framed.reset();
    for (std::size_t at = 0; at < _desk.laid_out.size() && !_desk.typed->focus.empty();
         ++at)
      if (_desk.laid_out[at].area.extent.x != 0 &&
          _desk.laid_out[at].area.extent.y != 0 &&
          holds(view, _desk.laid_out[at].panel, _desk.typed->focus))
        _framed = at;
    return _framed;
  }

  // Each answers here once it worked, as focus shows a panel on its way; panel move, a
  // drag sends many times a second, answers nothing (RV10).
  void command(VP::Call &call) override {
    const std::string panel =
        call.arguments().empty() ? std::string() : std::string(call.arguments().front());
    // A node panel move, grab or lines names that no docking owns, as a desk, goes to
    // the docking owning the panel holding it.
    const std::optional<Holder> holder =
        call.is(_move) || call.is(_grab) || call.is(_lines)
            ? holding(*call.view(_desk.view_name), panel)
            : std::nullopt;
    VP_VIEW::Docking &docking = docking_for(holder ? holder->panel : panel);
    if (call.is(_move)) {
      docking.move(call);
      docking.name_added(call);
    } else if (call.is(_grab)) {
      docking.grab(call, panel);
    } else if (call.is(_lines)) {
      docking.lines(call, panel);
    } else if (call.is(_hide)) {
      docking.hide(call, panel);
      docking.name_added(call);
      call.reply(std::format("hid {}", panel));
    } else if (call.is(_show)) {
      docking.show(call, panel);
      call.reply(std::format("showed {}", panel));
    } else if (call.is(_maximize)) {
      docking.maximize(call, panel);
    } else if (call.is(_close) || call.is(_close_force)) {
      docking.close(call, panel, call.is(_close_force));
      docking.name_added(call);
    } else if (call.is(_focus)) {
      docking.focus(call, panel);
    } else if (call.is(_list_command)) {
      call.no_step();
      list_kind(call, docking, panel);
    }
  }

  // panel list: the buttons of a kind's panels, of the docking whose panels show, as a
  // column dropping right under the menubar's button for them, where its hit hands the
  // place of the button whose hover sent the line to the list that shows them. The list
  // the press on that button shut a cook or two before stays shut (List.h).
  void list_kind(VP::Call &call, const VP_VIEW::Docking &docking, std::string_view kind) {
    VP_VIEW::Items panels = docking.listed(kind);
    if (panels.empty())
      throw std::runtime_error(std::format(
          "the desk shown holds less than two {} panels; its button shows or hides one",
          kind));
    const std::size_t count = panels.size();
    if (!_list.open(kind,
                    std::move(panels),
                    {static_cast<std::int32_t>(_pointer.x), _area->offset.y},
                    _cooks))
      return call.reply(std::format("shut the list of {} panels", kind));
    call.reply(std::format("listed the {} {} panels", count, kind));
  }

  // The docking a line is for: of those whose own the node it names is, the most
  // specific, as a desk's before the one seating the desks; for a kind or none, the most
  // specific shown whose own node has the keys, as of two desks shown the one a person
  // types in, though the panel holding it hides; with the keys in no node, the one that
  // had them last, as the desk a person typed in last, never the one whose name is
  // longer; else the most specific shown, else this one, which refuses what none takes.
  // A word naming a node has a dot, as a view's nodes are inside its top node, and a
  // kind none. The head, which takes the lines, looks each frame for its buttons, so it
  // knows the one that had the keys last.
  VP_VIEW::Docking &docking_for(std::string_view named) {
    const auto most = [&](const auto &takes) {
      VP_VIEW::Docking *found = nullptr;
      for (VP_VIEW::Docking *const docking : *_dockings)
        if (takes(*docking) && (!found || parent_of(docking->name()).size() >
                                              parent_of(found->name()).size()))
          found = docking;
      return found;
    };
    VP_VIEW::Docking *found = nullptr;
    if (named.find('.') != std::string_view::npos)
      found = most([&](const VP_VIEW::Docking &each) { return each.owns(named); });
    if (!found) {
      found = most(
          [](const VP_VIEW::Docking &each) { return each.shown() && each.holds_keys(); });
      if (found)
        _keys_were = found->name();
    }
    if (!found)
      found = most([&](const VP_VIEW::Docking &each) {
        return each.shown() && each.name() == _keys_were;
      });
    if (!found)
      found = most([](const VP_VIEW::Docking &each) { return each.shown(); });
    return found ? *found : *this;
  }

  const std::string &name() const override {
    return _desk.docking;
  }

  bool owns(std::string_view node) const override {
    return _desk.owns(node);
  }

  // The panel lines, each as its rule has it, by a line's edits of the view and nothing
  // of the part's own but what it leaves for later (Edit.h).
  void move(VP::Call &call) override {
    Edit edit = edit_of(call);
    move(edit);
  }
  void lines(VP::Call &call, const std::string &panel) override {
    Edit edit = edit_of(call);
    lines(edit, panel);
  }
  void hide(VP::Call &call, const std::string &panel) override {
    Edit edit = edit_of(call);
    hide(edit, panel);
  }
  void show(VP::Call &call, const std::string &panel) override {
    Edit edit = edit_of(call);
    show(edit, panel);
  }
  void maximize(VP::Call &call, const std::string &panel) override {
    Edit edit = edit_of(call);
    maximize(edit, panel);
  }
  void focus(VP::Call &call, std::string_view word) override {
    Edit edit = edit_of(call);
    focus(edit, word);
  }
  void close(VP::Call &call, const std::string &panel, bool force) override {
    Edit edit = edit_of(call);
    close(edit, panel, force);
  }

  // A line as it starts: the manifest read, as a line before the first frame comes before
  // the part's own read of it.
  Edit edit_of(VP::Call &call) {
    read_written(call.files());
    return {.desk = _desk, .later = _later, .call = call};
  }

  bool shown() const override {
    return _area && _area->extent.x != 0 && _area->extent.y != 0;
  }

  const VP_VIEW::Items &buttons() const override {
    return _own_buttons;
  }

  bool holds_keys() const override {
    return _desk.typed && !_desk.typed->focus.empty() && _desk.owns(_desk.typed->focus);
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
    const std::optional<std::size_t> now = focused(view);
    if (by_kind && now && std::ranges::find(kind, *now) != kind.end() &&
        kind_of(edit.desk.laid_out[*now].panel) == kind_of_chain(edit.desk.terminals))
      if (const std::string line =
              edit.desk.next_tab(view, edit.desk.laid_out[*now].panel);
          !line.empty()) {
        edit.call.commands().send(line);
        edit.call.reply(
            std::format("showed {}, in {}", line, edit.desk.laid_out[*now].panel));
        return;
      }
    auto next = now ? std::ranges::find(kind, *now) : kind.end();
    next = next == kind.end() || ++next == kind.end() ? kind.begin() : next;
    const Seated &panel = edit.desk.laid_out[*next];
    const std::string reader = edit.desk.reader_of(view, panel.panel);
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

  // The keys go with a stack's half as it shows, when the half it hid had them, as a
  // press on a tab of the half hidden shows that half.
  void follow_shown(VP::Cook &frame) {
    if (!_desk.typed || _desk.typed->focus.empty())
      return;
    const std::optional<Holder> holder = holder_of(frame.view(), _desk.typed->focus);
    if (!holder || !_desk.owns(holder->panel) || fronts(frame.view(), *holder).empty())
      return;
    if (const std::string reader = _desk.reader_of(frame.view(), holder->panel);
        !reader.empty() && reader != _desk.typed->focus)
      frame.commands().send(std::format("{}: focus {}", _desk.view_name, reader));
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
    if (const VP::View &now = edit.view();
        !seating_of(now, named + std::string(bar_node)))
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

  // The panels a line showed or moved, and those it gave room again, which hid before
  // it, as hid names them, each show at least a cell of text where the room allows,
  // each seam moved no further than that needs, as fit_seams says (F-366): after a show,
  // a restore or a move gave a half room again, or a panel beside a target took part of
  // its place, seams inside kept their place in the room, past the half's edge maybe.
  // In the last room with size this docking seated, so a desk behind another, handed no
  // room this frame, fits as it shows again; a docking that never had room, before a
  // first frame or a desk added behind another, fits at the first frame it has some, by
  // lines answering the last line that asked. A script of panel lines fits by its run's
  // room, while log save keeps the lines fit sent, so a replay sets the same ratios
  // (V08).
  void fit(Edit &edit,
           std::vector<std::string> panels,
           std::span<const std::string> hid,
           Spots before = {}) {
    const VP::View &view = edit.view();
    std::vector<Revealed> revealed;
    for (std::string &panel : revealed_in(view, hid)) {
      panels.push_back(panel);
      revealed.push_back({.panel = std::move(panel), .before = before});
    }
    if (edit.desk.docks_area.extent.x == 0 || edit.desk.docks_area.extent.y == 0) {
      // A line that showed, moved and revealed no panel waits for nothing, so it records
      // nothing: where its seams lay is no later line's before (F-366).
      if (panels.empty())
        return;
      // Each panel given room again gets its place back at once, by the line's own
      // lines, as shares of the room, so a later line reads the seams as typed lines
      // would; the share of the room a seam takes is owed until a room has size, and so
      // is the fit, which reads the seams as they lay before the first line that asked:
      // a panel in the way keeps a cell only once there is a room. At that frame only
      // the panels still seated and shown are fitted, and the fit's lines answer the
      // last line that asked (Call::asked), however many frames and lines came between:
      // its undo step takes them while no step done since changed a view, so an undo of
      // a show takes back its fit; the log keeps them where they run, so a replay sets
      // the same ratios, and none where it kept that line nowhere, as an undo's answer
      // or a replay's (F-366).
      const auto add_once = [](std::vector<std::string> &to,
                               std::span<const std::string> names) {
        for (const std::string &name : names)
          if (std::ranges::find(to, name) == to.end())
            to.push_back(name);
      };
      VP::View pushed = view;
      std::vector<std::pair<std::string, float>> ratios;
      edit.desk.push_places(
          pushed, revealed, shares_room, {0, 0}, ratios, &edit.later.due.owed);
      for (const auto &[split, ratio] : ratios) {
        send(edit, std::format("param set {} ratio {:.3f}", split, ratio));
        add_once(edit.later.due.moved, std::span(&split, 1));
      }
      add_once(edit.later.due.panels, panels);
      for (Spot &spot : before)
        if (!spot_of(edit.later.due.before, spot.split))
          edit.later.due.before.push_back(std::move(spot));
      edit.later.asked = edit.call.asked();
      return;
    }
    for (const auto &[split, ratio] : edit.desk.fitted(view,
                                                       {.panels = std::move(panels),
                                                        .revealed = std::move(revealed),
                                                        .before = std::move(before)}))
      send(edit, std::format("param set {} ratio {:.3f}", split, ratio));
  }

  // Where each panel named that shows lies once every panel shows, kept as a line hides
  // it, so a show gives it that room back (F-366). Along an axis a dock seated in the
  // room a maximize holds shares, in that room as it is, as that maximize's end moves the
  // place with the dock.
  void keep_places(Edit &edit, std::span<const std::string> panels) {
    const VP::View &view = edit.view();
    std::vector<OldPlace> places = places_in(view, edit.desk.docking);
    const auto shows = [&](std::string_view panel) {
      const std::string bar = std::string(panel) + std::string(bar_node);
      return seating_of(view, bar) && !hidden(view, bar);
    };
    std::erase_if(places, [&](const OldPlace &old) {
      return std::ranges::find(panels, old.panel) != panels.end() && shows(old.panel);
    });
    for (const std::string &panel : panels)
      if (shows(panel)) {
        const std::string bar = panel + std::string(bar_node);
        places.push_back(
            {.panel = panel,
             .spans = {
                 edit.desk.shown_place(view, bar, 0, edit.desk.held_along(view, bar, 0)),
                 edit.desk.shown_place(
                     view, bar, 1, edit.desk.held_along(view, bar, 1))}});
      }
    keep(edit, places_param, places_named(edit.desk.docking, places));
  }

  // A panel closed, moved, or new under a name one had, gets no place a hide kept for
  // what was there, so a show gives it the room it has, as at its close, not an older
  // one (F-366).
  void forget_place(Edit &edit, std::string_view panel) {
    std::vector<OldPlace> places = places_in(edit.view(), edit.desk.docking);
    if (std::erase_if(places, [&](const OldPlace &old) { return old.panel == panel; }) >
        0)
      keep(edit, places_param, places_named(edit.desk.docking, places));
  }

  // After a line seated a panel beside a target, its dock's seam where its place ends,
  // the panels under that place alone give it the room, as they give a shown panel its
  // own back (push_side): one it covers in part gives that part, one it covers whole, or
  // but for least_left, moves past it at its size, to half of the room left there, which
  // the next one gives (moved_past), and every other panel keeps its size (F-366). What
  // hides beside it gives way too (clear_hidden). The fit then gives each panel it moved
  // a cell.
  void make_room(Edit &edit, const std::string &panel) {
    const VP::View &view = edit.view();
    const std::string bar = panel + std::string(bar_node);
    const std::optional<Seating> seating = seating_of(view, bar);
    if (!seating || !connected(view, seating->split, whole_port))
      return fit(edit, {panel}, {});
    const std::string &split = seating->split;
    const glm::length_t along = cut_written(view, split)->along;
    // As the desk lay without the panel: the target in all of its dock's place.
    VP::View without = view;
    set_ratio(without, split, seating->half == 0 ? 0.0f : 1.0f);
    Spots before = edit.desk.spots_of(without);
    clear_hidden(edit, *seating, along);
    const std::size_t side = 1 - seating->half; // the panel's end its seam is at
    const bool sized =
        edit.desk.docks_area.extent.x > 0 && edit.desk.docks_area.extent.y > 0;
    VP::View pushed = edit.view();
    std::vector<std::pair<std::string, float>> ratios;
    push_side(pushed,
              bar,
              {along, side},
              seating->ratio,
              before,
              sized ? edit.desk.docks_area : shares_room,
              sized ? edit.desk.font->font.cell : glm::uvec2{0, 0},
              {cut_written, set_ratio},
              ratios,
              sized ? nullptr : &edit.later.due.owed,
              moved_past(edit.view(), bar, {along, side}, seating->ratio, before));
    for (const auto &[moved, ratio] : ratios) {
      send(edit, std::format("param set {} ratio {:.3f}", moved, ratio));
      if (!sized &&
          std::ranges::find(edit.later.due.moved, moved) == edit.later.due.moved.end())
        edit.later.due.moved.push_back(moved);
    }
    fit(edit, {panel}, {}, std::move(before));
  }

  // What hides in the half beside a panel a line seated there: the ratio each dock keeps
  // and the place each hidden panel had, moved clear of the panel's place, as far as it
  // is long where that covers them whole, so a show gives the panel back its size. One
  // it covers in part moves as far as it covers, but gives that part while a maximize
  // holds, whose end shows them all at once, as if they showed as the line ran (F-366).
  void clear_hidden(Edit &edit, const Seating &seated, glm::length_t along) {
    const VP::View &view = edit.view();
    const auto [low, high] = place_now(view, seated.split, along);
    const float edge = seated.ratio;
    const bool first = seated.half == 0;
    const float past = first ? edge - low : edge - high; // the way the panel pushes
    const bool all_at_once = edit.desk.maximize_holds(view);
    // How much of what ends at a point past the panel's place it leaves.
    const auto left = [&](float at) { return first ? at - edge : edge - at; };
    Spots docks;
    std::vector<std::string> panels;
    if (const VP::Connection *const other =
            connection_from(view, seated.split, half_ports[1 - seated.half]))
      for (const VP::Endpoint &to : other->to)
        if (to.port == area_port) {
          spots_in(view, to.node, whole_place, cut_written, docks);
          panels_in(view, to.node, panels);
        }
    std::vector<std::string> lines;
    for (const Spot &dock : docks)
      if (const Cut cut = *cut_written(view, dock.split);
          !dock.cuts && both_show(cut.kept) && left(cut.kept) <= least_left &&
          cut.along == along)
        lines.push_back(std::format("param set {} ratio {:.3f}",
                                    dock.split,
                                    share_in({0.0f, 1.0f}, cut.kept + past)));
    std::vector<OldPlace> places = places_in(view, edit.desk.docking);
    for (OldPlace &old : places) {
      auto &[from, to] = old.spans[along];
      float &near = first ? from : to; // its end at the panel, and the other
      float &far = first ? to : from;
      if (left(near) >= 0.0f || std::ranges::find(panels, old.panel) == panels.end())
        continue;
      const bool whole = left(far) <= least_left;
      const float moves = whole ? past : all_at_once ? 0.0f : edge - near;
      far = std::clamp(far + moves, low, high);
      near = whole ? near + past : edge;
    }
    for (const std::string &line : lines)
      send(edit, line);
    keep(edit, places_param, places_named(edit.desk.docking, places));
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
  void hide(Edit &edit, const std::string &panel) {
    keep_current(edit);
    hide_panel(edit, panel);
  }

  void close(Edit &edit, const std::string &panel, bool force) {
    keep_current(edit);
    close_panel(edit, panel, force);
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
      return edit.call.reply(
          std::format("closed {}, a copy alone: its kind stays", panel));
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
    send(edit,
         std::format("param set {} {} {}", edit.desk.docking, panels_param, listed));
    edit.call.reply(
        std::format("closed the {} panel, nodes and all: panel show {} brings it "
                    "back",
                    VP::joined(going),
                    panel));
  }

  // The kinds of its desk a panel is, which panel close lets go; none for a panel no
  // desk's lines add, as a desk's own docking seats. A node a panel holds goes alone or
  // not at all, so a tab's x, which names its node, never takes a whole kind.
  std::vector<std::string> kinds_closing(Edit &edit, const std::string &panel) const {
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
    if (const VP::Node *const pins = node_in(view, held.tabs.node);
        pins && pins->recipe == pins_recipe && edit.desk.owns(pins->name) &&
        edit.desk.not_written(pins->name)) {
      remove_pins(edit, pins->name);
      return true;
    }
    return false;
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
      if (node_in(edit.view(), terminal))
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

  // A panel given all the room, as a maximize or hiding each other panel gives it, hides
  // as the x on its tab asks: the docks above it give the others back the room they had,
  // as a second maximize does, and the one seating it hides its half; the docks seated in
  // the room a maximize held move as its restore moves them; each panel then keeps a cell
  // as a show keeps it.
  void give_back_hiding(Edit &edit,
                        std::span<const Seating> way,
                        const std::vector<HeldDock> &docks) {
    const VP::View &view = edit.view();
    const std::vector<std::string> hid =
        hidden_in(view, edit.desk.outermost_of(view).split);
    Spots before = edit.desk.spots_of(view);
    std::vector<std::string> given = maximized_in(view, edit.desk.docking);
    std::ranges::transform(way.subspan(1), std::back_inserter(given), &Seating::split);
    std::erase(given, way.front().split);
    send(edit, edit.desk.hides_line(way.front().split, way.front().half));
    for (const std::string &split : given)
      show_both(edit, split);
    rescale_held(edit, docks, false, &before);
    end_maximize(edit);
    fit(edit, {}, hid, std::move(before));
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
      const bool above = std::any_of(seating + 1, way.end(), [](const Seating &up) {
        return up.gives_none(up.half);
      });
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

  // The panels are its own view's, whichever view the line addressed, and every edit
  // names that view, in one group. Into another panel's middle a panel merges whole, and
  // into its own it gets a new tab; at an edge, a panel holding one content moves whole,
  // beside the target, a panel or a dock, and one holding several, as a stack, lets go of
  // the one it shows, which goes into a panel of its own beside it. A node a panel holds,
  // as a desk, moves as that panel, or out of the stack holding it, though it hides.
  void move(Edit &edit) {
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
    // A node named beside the panel holding it is that node, whatever tab its panel
    // shows: a terminal so named gains one more, as cli new sends, where its panel so
    // named hands over the conversation's tab it shows.
    bool named = false;
    if (const std::optional<Holder> holder = holding(edit.view(), panel)) {
      if (side == middle && holder->panel == target)
        return; // there already
      if (!holder->halves.empty())
        return move_held(edit, *holder, target, side);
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
      return;
    }
    if (move_output(edit, panel, target, side)) {
      order_docks(edit);
      return;
    }
    const VP::View &view = edit.view();
    const VP::View &top = *edit.call.view("");
    const VP::Connection *const into = feeding(view, panel + std::string(bar_node));
    const std::optional<Content> held = content_of(view, panel);
    const VP_VIEW::Graph *const graph = held ? edit.desk.graph_of(*held) : nullptr;
    const VP_VIEW::Terminal *const terminal =
        held ? edit.desk.terminal_in(*held) : nullptr;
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
                            panel,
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
      const VP::Node &node = *node_in(view, pins);
      if (itself && deck.empty() &&
          split_names(param_value(node, holds_param)).size() < 2)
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
    const std::string project(param_value(*node_in(view, deck), project_param));
    add_pins(edit, project, {}, panel, panel, side);
    return true;
  }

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
      // To the view current, as a line typed there goes, whose conversation it starts,
      // once the keys reach the terminal, which its tab comes to: a focus line moves them
      // the frame after.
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
      const std::string project(param_value(*node_in(view, kept), project_param));
      add_pins(edit, project, {}, panel, panel, middle);
    } else {
      throw std::runtime_error(std::format(
          "{} takes no new tab: a panel holding a graph, a terminal, an editor, a "
          "deck or pins takes one",
          panel));
    }
  }

  // A content made for a panel goes beside the target, at the side given, in a panel of
  // its own, or into its middle, stacked with what it holds, as a tab of its strip.
  void seat_or_join(Edit &edit,
                    const Content &content,
                    const std::string &panel,
                    const std::string &target,
                    std::string_view side) {
    if (side == middle)
      join(edit, content, target);
    else
      seat_new(edit, content, panel, target, side);
  }

  // A panel dropped in another's middle merges into it, every tab it holds going there:
  // a terminal a split added hands its conversations' tabs to the terminal there, and
  // pins a move added hand theirs to the pins there, and each goes, so a split folds
  // back; a terminal dropped onto one a split added takes that one's the same way, so
  // the fold leaves one terminal, its output kept, either way it was dragged, not two
  // tabs of one label, the one the split added showing nearly nothing; any other
  // content, a stack whole, joins the target's in a stack, under one strip of tabs.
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
    VP_VIEW::Terminal *const terminal = edit.desk.terminal_in(*held);
    if (VP_VIEW::Terminal *const taking = edit.desk.terminal_in(*there);
        terminal && taking) {
      if (edit.desk.added(terminal->name()))
        return fold_terminal(edit, *terminal, *taking);
      if (edit.desk.added(taking->name()))
        return fold_terminal(edit, *taking, *terminal);
    }
    if (const VP::Node *const pins = node_in(view, held->tabs.node);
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

  // A panel holding nothing holds the content: its room, and its tabs in place of what
  // fed the panel's while it held nothing, which goes on feeding the rest it fed.
  void fill(Edit &edit, const Content &content, const std::string &target) {
    const std::string_view name = edit.desk.content_name(content);
    const std::string tabs = target + std::string(tabs_node);
    const std::string hit = target + std::string(hit_node);
    if (const VP::Connection *const fed =
            connection_into(edit.view(), tabs, items_port)) {
      VP::Connection rest = *fed; // copied: each edit replaces the view
      std::erase_if(rest.to, [&](const VP::Endpoint &to) {
        return (to.node == tabs || to.node == hit) && to.port == items_port;
      });
      send(edit, std::format("disconnect {}", rest.name));
      if (!rest.to.empty())
        connect(edit, rest);
    }
    connect(edit,
            {.name = free_name(edit, std::format("{}-area", name)),
             .from = {target + std::string(bar_node), std::string(rest_port)},
             .to = content.area});
    connect(edit,
            {.name = free_name(edit, std::format("{}-{}", name, tabs_port)),
             .from = content.tabs,
             .to = {{tabs, std::string(items_port)}, {hit, std::string(items_port)}}});
  }

  // A terminal a split added goes, the terminal taking its conversations' tabs after its
  // own, with what they show, and showing the one it showed, and the keys going there if
  // it had them.
  void fold_terminal(Edit &edit, VP_VIEW::Terminal &terminal, VP_VIEW::Terminal &taking) {
    // Copied first: each edit replaces the view, and binds the terminals anew.
    const std::string leaving = terminal.name();
    const std::string took = taking.name();
    const std::size_t chat = terminal.shown();
    const std::string showing = chat > 0 ? terminal.chat_line(chat) : std::string();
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
    const VP::Node &node = *node_in(view, pins);
    const std::string shown(param_value(node, shown_param));
    std::vector<std::string> taking =
        split_names(param_value(*node_in(view, into), holds_param));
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

  // Every dock listed before the panels, each after the dock seating it, from the
  // outermost down: a dock draws the ground over its whole area, which covers the seam of
  // a dock inside it drawn before it, as one a move put inside a dock listed after it.
  // As node moves, which the kept file names, so a restart lists them so too.
  void order_docks(Edit &edit) {
    const VP::View &view = edit.view();
    std::vector<std::string> docks;
    std::size_t first_panel = view.nodes.size();
    if (const VP::Connection *const root = edit.desk.room_of(view))
      for (const VP::Endpoint &to : root->to)
        if (to.node != edit.desk.docking)
          nest(view, to, docks, first_panel);
    const auto listed = [&](std::string_view node) {
      return std::ranges::find(view.nodes, node, &VP::Node::name) - view.nodes.begin();
    };
    if (first_panel == view.nodes.size() || docks.empty() ||
        (std::ranges::is_sorted(docks, {}, listed) &&
         static_cast<std::size_t>(listed(docks.back())) < first_panel))
      return;
    const std::string before =
        view.nodes[first_panel].name; // each edit replaces the view
    for (const std::string &dock : docks)
      send(edit, std::format("node move {} {}", dock, before));
  }

  // The dock seating the panel moves with it: its other half takes its place, and it
  // takes the target's place, its halves the two, so every dock stays listed before the
  // panels whose ground it draws first, and a connection is named for what it seats, as
  // the manifest's own are. Beside the dock seating it, the panel goes beside what that
  // dock seats beside it, in the share beside a dock. A share the line gives is of the
  // dock's place after the move once every panel shows, as the desks' lines count it;
  // with none, as a drop sends, the panel is as long as the drop's preview lit, a share
  // of the target's place as it lay before, so the room the panel leaves goes to the
  // target, not to both. In the room a maximize holds each is of the place as it is now,
  // and the maximize's restore moves the seam to the same share of that room once every
  // panel shows (F-366). Only the panels under its place give it the room (make_room).
  void move_beside(Edit &edit,
                   const std::string &panel,
                   const std::string &target,
                   std::string_view side) {
    const VP::View &view = edit.view();
    const Outermost outermost = edit.desk.outermost_of(view);
    const VP::Connection *const into = feeding(view, panel + std::string(bar_node));
    const std::string split = into->from.node;
    const std::string_view other =
        into->from.port == half_ports[0] ? half_ports[1] : half_ports[0];
    const VP::Connection *const rest = connection_from(view, split, other);
    const VP::Connection *const above = feeding(view, split);
    // Alone in a dock its desk's lines add, as the panel beside it closed: that dock
    // stays, both halves empty, for the kinds those lines seat there (F-381).
    if (!rest && above && split != seat_of(view, target)) {
      const std::string seated = into->name; // copied: an edit replaces the view
      forget_place(edit, panel);
      send(edit, std::format("disconnect {}", seated));
      return dock_in(edit, panel, target, side);
    }
    if (!rest || !above)
      throw std::runtime_error(
          std::format("{} seats {} alone, or has no Rect", split, panel));
    const float ratio = ratio_for(edit, view, target, side);
    const std::string beside =
        split == seat_of(view, target) ? seated_by(rest->to.front().node) : target;
    const std::string seat = seat_of(view, beside);
    const bool across = side == "left" || side == "right";
    const glm::length_t along = across ? 0 : 1;
    const bool held = edit.desk.held_room(view, seat);
    const bool first = side == "left" || side == "top";
    const auto [low, high] = place_now(view, seat_of(view, target), along);
    const float lit = (first ? ratio : 1.0f - ratio) * (high - low);
    // Copied first: each edit replaces the view these point into.
    const VP::Connection into_panel = *into, into_target = *feeding(view, seat),
                         into_rest = *rest, into_split = *above;
    const bool sibling = into_target.name == into_rest.name;
    forget_place(edit, panel);
    send(edit, std::format("disconnect {}", into_panel.name));
    send(edit, std::format("disconnect {}", into_rest.name));
    if (!sibling) {
      send(edit, std::format("disconnect {}", into_split.name));
      send(edit, std::format("disconnect {}", into_target.name));
      reseat(edit, into_split, split, into_rest.to.front());
      reseat(edit, into_target, seat, {split, std::string(area_port)});
    }
    seat_halves(edit, split, panel, beside, side);
    send(edit, std::format("param set {} axis {}", split, across ? "x" : "y"));
    // Its dock comes with it, showing both, whichever half it hid where it was.
    if (!held_param(edit.view(), split, hides_param).empty())
      send(edit, std::format("param unset {} {}", split, hides_param));
    // In a whole, of its place read as the lines left it.
    const VP::View &moved = edit.view();
    const auto [from, to] = place_now(moved, split, along);
    send(edit,
         std::format("param set {} ratio {:.3f}",
                     split,
                     !connected(moved, split, whole_port) ? ratio
                     : edit.share
                         ? edit.desk.in_shown(moved, split, along, ratio, held)
                         : share_in({0.0f, 1.0f}, first ? from + lit : to - lit)));
    keep_outermost(edit, outermost);
    hold_seated(edit, panel, held);
    make_room(edit, panel);
  }

  // The dock the docking's room fed stays its outermost, as a desk's lines seat the desk
  // in it and the desks part its room as it comes back, which its desk.log leaves to it:
  // a move that seated another there swaps the two, each taking the other's seat, halves
  // and split, so the panels show as the move left them, and the room keeps its name.
  void keep_outermost(Edit &edit, const Outermost &was) {
    const VP::View &view = edit.view();
    const std::string now = edit.desk.outermost_of(view).split;
    if (was.split.empty() || now.empty() || now == was.split ||
        !dock_named(view, seated_by(was.split)) || !dock_named(view, seated_by(now)))
      return;
    const auto swapped = [&](const std::string &node) {
      return node == was.split ? now : node == now ? was.split : node;
    };
    const auto half = [&](const VP::Endpoint &from) {
      return swapped(from.node) != from.node &&
             std::ranges::find(half_ports, from.port) != half_ports.end();
    };
    const auto seats = [&](const VP::Endpoint &to) {
      return to.port == area_port && swapped(to.node) != to.node;
    };
    // Copied first: each edit replaces the view these point into.
    std::vector<VP::Connection> moving;
    for (const VP::Connection &connection : view.connections)
      if (half(connection.from) || std::ranges::any_of(connection.to, seats))
        moving.push_back(connection);
    // A dock is one node here, its split's params its own, as split.ratio, else the
    // split's own: x and half, neither half hidden.
    const std::array<std::string, 2> splits{was.split, now};
    std::array<std::string, 2> axes, ratios, hides;
    for (std::size_t at = 0; at < splits.size(); ++at) {
      const VP::Node &node = *node_in(view, seated_by(splits[at]));
      const std::string_view axis = param_value(node, "split.axis");
      const std::string_view ratio = param_value(node, "split.ratio");
      axes[at] = axis.empty() ? "x" : axis;
      ratios[at] = ratio.empty() ? "0.5" : ratio;
      hides[at] = param_value(node, std::format("split.{}", hides_param));
    }
    // The docks its params name, read before a line renames any.
    std::vector<std::string> maximized =
        docks_kept(view, edit.desk.docking, maximized_param);
    std::vector<std::string> seated = docks_kept(view, edit.desk.docking, seated_param);
    const std::string room = edit.desk.room_of(view)->name;
    for (const VP::Connection &connection : moving)
      send(edit, std::format("disconnect {}", connection.name));
    for (VP::Connection connection : moving) {
      const auto into = std::ranges::find_if(connection.to, seats);
      if (half(connection.from))
        connection.from.node = swapped(connection.from.node);
      for (VP::Endpoint &to : connection.to)
        if (seats(to))
          to.node = swapped(to.node);
      if (connection.name == room && !named(edit.view(), was.room))
        connection.name = was.room;
      else if (connection.name != room && into != connection.to.end())
        connection.name = free_name(edit, short_name(seated_by(into->node)));
      connect(edit, connection);
    }
    for (std::size_t at = 0; at < splits.size(); ++at) {
      send(edit, std::format("param set {} axis {}", splits[at], axes[1 - at]));
      send(edit, std::format("param set {} ratio {}", splits[at], ratios[1 - at]));
      if (hides[at] != hides[1 - at])
        send(edit,
             hides[1 - at].empty()
                 ? std::format("param unset {} {}", splits[at], hides_param)
                 : std::format(
                       "param set {} {} {}", splits[at], hides_param, hides[1 - at]));
    }
    // Its params name docks so too, each by the place it holds (F-366).
    for (std::vector<std::string> *const kept : {&maximized, &seated})
      for (std::string &split : *kept)
        split = swapped(split);
    keep(edit, maximized_param, docks_named(edit.desk.docking, maximized));
    keep(edit, seated_param, docks_named(edit.desk.docking, seated));
    // And so does a fit waiting for a room: where each seam lay, which the pushes moved,
    // and what they owe.
    for (Spot &spot : edit.later.due.before)
      spot.split = swapped(spot.split);
    for (std::string &split : edit.later.due.moved)
      split = swapped(split);
    for (Owed &owed : edit.later.due.owed)
      owed.split = swapped(owed.split);
  }

  // A split's halves seat the panel and the target, the panel at the side given, each by
  // its seat, a panel's bar or a dock's split.
  void seat_halves(Edit &edit,
                   const std::string &split,
                   const std::string &panel,
                   const std::string &target,
                   std::string_view side) {
    const bool first = side == "left" || side == "top";
    const std::array halves_of{first ? panel : target, first ? target : panel};
    for (std::size_t at = 0; at < halves_of.size(); ++at)
      connect(edit,
              {.name = free_name(edit, short_name(halves_of[at])),
               .from = {split, std::string(half_ports[at])},
               .to = {{seat_of(edit.view(), halves_of[at]), std::string(area_port)}}});
  }

  // The dock seating the panel goes, its other half taking its place. One its desk's
  // lines add stays, its half empty, which gets none of its room: those lines seat
  // their kind there as it comes back, and the desks part a desk's room in its root.
  void leave(Edit &edit, const std::string &panel) {
    const VP::View &view = edit.view();
    const std::string split = feeding(view, panel + std::string(bar_node))->from.node;
    const std::string_view half = feeding(view, panel + std::string(bar_node))->from.port;
    const VP::Connection *const rest = connection_from(
        view, split, half == half_ports[0] ? half_ports[1] : half_ports[0]);
    if (edit.desk.manifest && edit.desk.in_manifest(parent_of(split)))
      return;
    const VP::Connection *const above = feeding(view, split);
    if (!rest || !above)
      throw std::runtime_error(
          std::format("{} seats {} alone, or has no Rect", split, panel));
    const VP::Connection seats = *above;
    const VP::Endpoint kept = rest->to.front();
    send(edit, std::format("node remove keep {}", parent_of(split)));
    if (named(edit.view(), seats.name))
      send(edit, std::format("disconnect {}", seats.name));
    reseat(edit, seats, split, kept);
  }

  // The stack the panel holds goes, the content it hid taking its place in the panel;
  // the content it showed, which it returns, is left unconnected, for its new place.
  Content unstack(Edit &edit, const std::string &panel) {
    const VP::View &view = edit.view();
    const std::string stack = stack_of(view, *content_of(view, panel));
    return let_go(edit, stack, edit.desk.shown_of(view, stack));
  }

  // A stack lets go of a half's content, which it returns unconnected, for its new
  // place: the other half's takes the stack's place, its room and its tabs, in a panel or
  // in a stack's half.
  Content let_go(Edit &edit, const std::string &stack, std::size_t half) {
    const VP::View &view = edit.view();
    const std::optional<Content> going = half_of(view, stack, half);
    const std::optional<Content> staying = half_of(view, stack, 1 - half);
    const VP::Connection *const room = feeding(view, stack + std::string(switch_node));
    const VP::Connection *const tabs =
        connection_from(view, stack + std::string(switch_tabs_node), tabs_port);
    if (!going || !staying || !room || !tabs)
      throw std::runtime_error(std::format("{} holds no content in a half", stack));
    const VP::Connection into_room = *room; // copied: each edit replaces the view
    const VP::Connection out_tabs = *tabs;
    send(edit, std::format("node remove keep {}", stack));
    connect(edit, {.name = into_room.name, .from = into_room.from, .to = staying->area});
    const std::string named_tabs =
        std::format("{}-{}", edit.desk.content_name(*staying), tabs_port);
    connect(
        edit,
        {.name = free_name(edit, named_tabs), .from = staying->tabs, .to = out_tabs.to});
    return *going;
  }

  // The pointer takes the panel holding the node, as a press on its strip would, while
  // the press that sent the line still holds, and a drop moves the node, so a project
  // tab dragged off the menubar moves its desk: asked of the node following the pointer,
  // in its seats. Refused for a node no panel it seats holds; nothing for a press let go
  // already, as in the frame that sent it.
  void grab(VP::Call &call, const std::string &node) override {
    const VP::View &view = *call.view(_desk.view_name);
    const std::optional<Holder> holder = holding(view, node);
    const auto seated =
        holder ? std::ranges::find(_desk.laid_out, holder->panel, &Seated::panel)
               : _desk.laid_out.end();
    if (seated == _desk.laid_out.end())
      throw std::runtime_error(std::format(
          "{} is in no panel {} seats; ls lists the nodes", node, _desk.docking));
    if (!_pressing)
      return;
    _given = {.panel = seated->panel,
              .node = node,
              .splits = _desk.splits(view, *call.view(""), seated->panel),
              .count = _given.count + 1,
              .after = _cooks};
    _seats->grab = _given;
  }

  // The share of its room a dock's first half takes as a panel moves beside a target: as
  // the line's last word gives the one moved, else as ratio_beside has it.
  float ratio_for(const Edit &edit,
                  const VP::View &view,
                  std::string_view target,
                  std::string_view side) {
    if (!edit.share)
      return ratio_beside(view, target, side);
    return side == "left" || side == "top" ? *edit.share : 1.0f - *edit.share;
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
    const VP::Node *const own = node_in(view, panel);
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
      edit.desk.lay_out(
          view, top, kept.empty() ? held.front() : kept.front(), true, lines);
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

  // A stack in the target's place holds what it held and the content, which shows.
  void join(Edit &edit, const Content &content, const std::string &target) {
    const VP::View &view = edit.view();
    const Content held = *content_of(view, target);
    const VP::Connection room =
        *connection_from(view, target + std::string(bar_node), rest_port);
    const VP::Connection tabs =
        *connection_into(view, target + std::string(tabs_node), items_port);
    const std::string stack =
        free_node(view, std::format("{}.{}", parent_of(target), stack_recipe));
    const std::string switcher = stack + std::string(switch_node);
    const std::string tabs_of = stack + std::string(switch_tabs_node);
    const std::string parent(parent_of(target));
    // A content under a find bar goes with it, as a graph copied.
    const bool finding = finder_of(view, content.tabs.node) ==
                         std::format("{}.{}", parent, edit.desk.content_name(content));
    send(edit,
         std::format("node add {} recipe={} param={}={}",
                     stack,
                     stack_recipe,
                     shown_switch,
                     half_ports[1]));
    // With no strip to press a tab on, the keys say which half shows. Read anew: each
    // edit replaces the view.
    const VP::View &added = edit.view();
    if (const VP::Connection *const keys =
            connection_into(added, edit.desk.docking, typed_port);
        keys && stripless(added, target))
      connect(edit,
              {.name = keys->name,
               .from = keys->from,
               .to = {{switcher, std::string(typed_port)}}});
    // Listed before the target, the content joining it too, so the panel's strip draws
    // over both, and before what draws over the panels.
    send(edit, std::format("node move {} {}", stack, target));
    // A content of another node's, as a desk the desks node holds, stays listed there.
    if (const std::string moved =
            std::format("{}.{}", parent, edit.desk.content_name(content));
        node_in(edit.view(), moved))
      send(edit, std::format("node move {} {}", moved, target));
    if (finding)
      send(edit,
           std::format(
               "node move {}.{} {}", parent, edit.desk.tabs_name(content), target));
    send(edit, std::format("disconnect {}", room.name));
    send(edit, std::format("disconnect {}", tabs.name));
    connect(edit,
            {.name = room.name,
             .from = room.from,
             .to = {{switcher, std::string(area_port)}}});
    const std::array contents{held, content};
    for (std::size_t half = 0; half < contents.size(); ++half) {
      const std::string_view name = edit.desk.content_name(contents[half]);
      // The first half's room goes to the tabs too, by which they find the switch.
      VP::Connection room_of{.name = free_name(edit, std::format("{}-area", name)),
                             .from = {switcher, std::string(half_ports[half])},
                             .to = contents[half].area};
      if (half == 0)
        room_of.to.push_back({tabs_of, std::string(half_ports[0])});
      connect(edit, room_of);
      connect(edit,
              {.name = free_name(edit, std::format("{}-{}", name, tabs_port)),
               .from = contents[half].tabs,
               .to = {{tabs_of, std::format("{}-{}", half_ports[half], tabs_port)}}});
    }
    connect(edit,
            {.name = free_name(edit, std::format("{}-{}", short_name(stack), tabs_port)),
             .from = {tabs_of, std::string(tabs_port)},
             .to = tabs.to});
  }

  // A new panel holds the content, in a new dock in the target's place (dock_in); the
  // panel takes what the one the content left takes, its theme, its font and its atlas,
  // but its room and its tabs. It is named for the kind it holds, numbered while a panel
  // has that name, as ide.output2-panel, not for the node its content is, as
  // ide.output-bar, so its button reads as the manifest's panels' do and panel focus
  // finds it by its kind.
  void seat_new(Edit &edit,
                const Content &content,
                const std::string &source,
                const std::string &target,
                std::string_view side) {
    const VP::View &view = edit.view();
    const std::string parent(parent_of(target));
    // As move reads it, since a line before the first frame comes before start.
    std::vector<std::string> kinds;
    edit.desk.kinds_in(view, content, kinds);
    const std::string panel = free_node(
        view,
        std::format("{}.{}",
                    parent,
                    kinds.empty() ? edit.desk.content_name(content) : kinds.front()),
        panel_suffix);
    forget_place(edit, panel);
    const std::string own = source + ".";
    std::vector<VP::Connection> grown;
    for (const VP::Connection &connection : view.connections) {
      VP::Connection more = connection;
      for (const VP::Endpoint &to : connection.to) {
        const bool room =
            to.node == source + std::string(bar_node) && to.port == area_port;
        if (to.node.starts_with(own) && !room && to.port != items_port)
          more.to.push_back({panel + to.node.substr(source.size()), to.port});
      }
      if (more.to.size() != connection.to.size())
        grown.push_back(std::move(more));
    }
    // From a panel with no strip, as the desks', into one with none.
    send(edit,
         std::format("node add {} recipe={}{}",
                     panel,
                     panel_recipe,
                     stripless(view, source) ? " param=bar.size=0" : ""));
    send(edit, std::format("node move {} {}", panel, edit.desk.docking));
    for (const VP::Connection &connection : grown) {
      send(edit, std::format("disconnect {}", connection.name));
      connect(edit, connection);
    }
    const std::string_view name = edit.desk.content_name(content);
    connect(edit,
            {.name = free_name(edit, std::format("{}-area", name)),
             .from = {panel + std::string(bar_node), std::string(rest_port)},
             .to = content.area});
    connect(edit,
            {.name = free_name(edit, std::format("{}-{}", name, tabs_port)),
             .from = content.tabs,
             .to = {{panel + std::string(tabs_node), std::string(items_port)},
                    {panel + std::string(hit_node), std::string(items_port)}}});
    dock_in(edit, panel, target, side);
  }

  // A panel no dock seats goes beside the target, in a new dock in the target's place,
  // listed before it, so its ground draws first; the dock takes the theme the panel's
  // ground takes and the metrics its strip takes, so a drag of its seam keeps each half a
  // cell as the docking does. A share the line gives is of the target's place once every
  // panel shows, or as it is now in the room a maximize holds; with none it is as it is
  // now, as a drop's preview lights it, and only the panels under it give it the room, as
  // a move's.
  void dock_in(Edit &edit,
               const std::string &panel,
               const std::string &target,
               std::string_view side) {
    const VP::View &view = edit.view();
    const Outermost outermost = edit.desk.outermost_of(view);
    const std::string dock =
        free_node(view, std::format("{}.{}", parent_of(target), dock_recipe));
    std::vector<VP::Connection> grown;
    for (const VP::Connection &connection : view.connections) {
      VP::Connection more = connection;
      for (const VP::Endpoint &to : connection.to)
        if (to.node == panel + ".rects")
          more.to.push_back({dock + ".rects", to.port});
        else if (to.node == panel + std::string(bar_node) && to.port == font_port)
          more.to.push_back({dock + std::string(split_node), to.port});
      if (more.to.size() != connection.to.size())
        grown.push_back(std::move(more));
    }
    const std::string seat = seat_of(view, target);
    const glm::length_t along = side == "left" || side == "right" ? 0 : 1;
    const bool held = edit.desk.held_room(view, seat);
    const VP::Connection seats = *feeding(view, seat);
    // The new dock counts in the whole the dock it goes into counts in, the outermost
    // for a target it seats, as a desk's docks do.
    const std::optional<Seating> above = seating_of(view, seat);
    const VP::Connection *const whole =
        connection_into(view, above ? above->split : outermost.split, whole_port);
    const float share = ratio_for(edit, view, target, side);
    const float ratio = !whole       ? share
                        : edit.share ? edit.desk.in_shown(view, seat, along, share, held)
                                     : share_in(place_now(view, seat, along), share);
    const std::optional<VP::Connection> wholes =
        whole ? std::optional(VP::Connection{.name = whole->name, .from = whole->from})
              : std::nullopt;
    send(edit,
         std::format("node add {} recipe={} param=split.axis={} param=split.ratio={:.3f}",
                     dock,
                     dock_recipe,
                     along == 0 ? "x" : "y",
                     ratio));
    send(edit, std::format("node move {} {}", dock, target));
    if (wholes)
      connect(edit,
              {.name = wholes->name,
               .from = wholes->from,
               .to = {{dock + std::string(split_node), std::string(whole_port)}}});
    for (const VP::Connection &connection : grown) {
      send(edit, std::format("disconnect {}", connection.name));
      connect(edit, connection);
    }
    send(edit, std::format("disconnect {}", seats.name));
    reseat(edit, seats, seat, {dock + std::string(split_node), std::string(area_port)});
    seat_halves(edit, dock + std::string(split_node), panel, target, side);
    keep_outermost(edit, outermost);
    hold_seated(edit, panel, held);
    make_room(edit, panel);
  }

  // A panel its desk's lines brought back finding its place taken, as another panel moved
  // there while it was gone, gets another: the half of a dock no panel is in, as its own
  // close left the one it was in, else beside the panel with the most room, which shares
  // it, along its longer side; false with neither (F-380).
  bool find_place(Edit &edit, const std::string &panel) {
    const VP::View &view = edit.view();
    std::vector<std::string> docks;
    std::size_t first_panel = view.nodes.size();
    if (const VP::Connection *const root = feeding(view, edit.desk.docking))
      for (const VP::Endpoint &to : root->to)
        if (to.node != edit.desk.docking)
          nest(view, to, docks, first_panel);
    for (const std::string &dock : docks)
      for (const std::string_view half : half_ports)
        if (!connection_from(view, dock + std::string(split_node), half)) {
          connect(edit,
                  {.name = free_name(edit, short_name(panel)),
                   .from = {dock + std::string(split_node), std::string(half)},
                   .to = {{panel + std::string(bar_node), std::string(area_port)}}});
          return true;
        }
    const auto room_of = [&](const Seated &seated) {
      const std::string bar = seated.panel + std::string(bar_node);
      return feeding(view, bar) && !hidden(view, bar)
                 ? static_cast<std::uint64_t>(seated.area.extent.x) * seated.area.extent.y
                 : std::uint64_t{0};
    };
    const auto widest = std::ranges::max_element(edit.desk.laid_out, {}, room_of);
    if (widest == edit.desk.laid_out.end() || room_of(*widest) == 0)
      return false;
    const glm::uvec2 extent = widest->area.extent;
    const std::string target = widest->panel; // copied: a line may seat them anew
    dock_in(edit, panel, target, extent.x >= extent.y ? "right" : "bottom");
    order_docks(edit);
    return true;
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
    const VP::Node &node = *node_in(view, deck);
    // Copied first: each edit replaces the view these point into.
    const std::string moved = deck_shows(node, shown_by(view), hosts);
    if (moved.empty())
      throw std::runtime_error(std::format("{} shows no view to move", deck));
    std::vector<std::string> left = split_names(param_value(node, holds_param));
    std::erase(left, moved);
    const VP::Connection *const room = connection_from(view, deck, moved);
    const std::optional<VP::Connection> pane = room ? std::optional(*room) : std::nullopt;
    const std::string kind(kind_of(panel));
    const std::string into =
        free_node(view, std::format("{}.{}", parent_of(target), kind));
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
    seat_new(edit,
             {.area = {{into, std::string(area_port)}},
              .tabs = {into, std::string(tabs_port)}},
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
    const VP::Node &node = *node_in(view, pins);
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
         left.empty()
             ? std::format("param unset {} {}", pins, shown_param)
             : std::format("param set {} {} {}", pins, shown_param, left.front()));
    if (left.empty() && !switcher.empty())
      send(edit, std::format("param set {} {} {}", switcher, shown_param, project_half));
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
    seat_or_join(edit,
                 {.area = {{into, std::string(area_port)}},
                  .tabs = {into, std::string(tabs_port)}},
                 panel,
                 target,
                 side);
    send(edit, std::format("node add {} recipe={}", drawn, previews_recipe));
    send(edit, std::format("node move {} {}", drawn, edit.desk.docking));
    connect(
        edit,
        {.name = free_name(edit, std::format("{}-{}", short_name(into), previews_port)),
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
    const VP::Node *const pins = node_in(view, node);
    if (!pins || pins->recipe != pins_recipe || !edit.desk.not_written(node))
      return false;
    remove_pins(edit, node);
    return true;
  }

  // Pins a move added go, with the panel holding them and the previews drawing them.
  void remove_pins(Edit &edit, const std::string pins) {
    const VP::Connection *const drawing =
        connection_from(edit.view(), pins, previews_port);
    const std::vector<VP::Endpoint> drawers =
        drawing ? drawing->to : std::vector<VP::Endpoint>();
    remove_seated(edit, pins);
    send(edit, std::format("node remove keep {}", pins));
    for (const VP::Endpoint &drawer : drawers)
      send(edit, std::format("node remove keep {}", drawer.node));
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
    const std::vector<std::string> beside =
        edit.call.files().list(path.parent_path().string());
    if (std::ranges::find(beside, path.filename().string()) == beside.end()) {
      edit.later.showing = {.line =
                                std::format("{}: tab new {}", edit.desk.view_name, text),
                            .binds = edit.desk.binds};
      return;
    }
    send(edit, std::format("param set {} file {}", text, VP::quoted(file)));
    send(edit, std::format("close {}", VP::quoted(file)));
  }

  // A text-area like the editor's, in a panel of its own beside the target. Returns its
  // text node.
  std::string add_editor(Edit &edit,
                         const VP_VIEW::Editor &editor,
                         const std::string &panel,
                         const std::string &target,
                         std::string_view side) {
    const Copy text = add_copy(
        edit, editor.name(), editors_port, edit.desk.editors->back()->name(), false);
    seat_new(edit, text.content, panel, target, side);
    return text.node;
  }

  // A copy of a chained content: its node in the chain, and what a panel holds of it.
  struct Copy {
    std::string node;
    Content content;
  };

  // A content of a chained kind, an editor, a graph or a terminal, copied by its node in
  // the chain, with its find bar, whose host is then the copy: each takes what the one
  // copied takes but its room, its place in the chain and a graph's place, and, given
  // params, the copied one's params but the one named without, as a graph's where it is,
  // and not a terminal's conversations, and, given none, its kind alone. The copy goes in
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
    const std::string finder_room =
        finder.empty() ? std::string() : room_in(view, finder);
    std::vector<VP::Param> finding =
        finder.empty() ? std::vector<VP::Param>() : node_in(view, finder)->params;
    for (VP::Param &param : finding)
      if (param.key == host_param)
        param.value = node;
    // A copy given no params still takes its kind, so the rules for its chain hold for
    // its panel too, as an editor's unsaved files keep it.
    const std::string kind_key =
        std::format("{}.{}", chained.substr(content.size() + 1), kind_param);
    std::vector<VP::Param> given = node_in(view, content)->params;
    std::erase_if(given, [&](const VP::Param &param) {
      return param.key == without || (!params && param.key != kind_key);
    });
    // The find bar first, as the manifest lists its own before what it finds in.
    if (!finder.empty())
      add_like(edit, finder, finder_fresh, finding);
    add_like(edit, content, fresh, given);
    Copy copy{.node = node,
              .content = {
                  .area = {{fresh + room.substr(content.size()), std::string(area_port)}},
                  .tabs = {node, std::string(tabs_port)}}};
    if (!finder.empty()) {
      const std::string found = finder_fresh + finder_room.substr(finder.size());
      connect(edit,
              {.name = free_name(
                   edit, std::format("{}-{}", short_name(finder_fresh), rest_port)),
               .from = {found, std::string(rest_port)},
               .to = copy.content.area});
      copy.content.area = {{found, std::string(area_port)}};
    }
    for (const std::string &line : chain_splicing(
             edit.view(),
             node,
             chain_port,
             last,
             free_name(edit, std::format("{}-{}", short_name(fresh), chain_port))))
      send(edit, line);
    return copy;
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
      VP::Connection more = connection;
      for (const VP::Endpoint &to : connection.to)
        if (to.node.starts_with(own) && to.port != area_port && to.port != before_port &&
            to.port != place_port)
          more.to.push_back({fresh + to.node.substr(like.size()), to.port});
      if (more.to.size() != connection.to.size())
        grown.push_back(std::move(more));
    }
    // A value holding a blank, as the folder a graph shows may, is no part of a word of
    // node add, so a line of its own sets it, as the desks keep one (F-378).
    std::string add =
        std::format("node add {} recipe={}", fresh, node_in(view, like)->recipe);
    std::vector<std::string> sets;
    for (const VP::Param &param : params)
      if (param.value.find_first_of(VP::blanks) == std::string::npos)
        add += std::format(" param={}={}", param.key, param.value);
      else
        sets.push_back(set_line(fresh, param.key, VP::quoted(param.value)));
    send(edit, add);
    for (const std::string &line : sets)
      send(edit, line);
    send(edit, std::format("node move {} {}", fresh, edit.desk.docking));
    for (const VP::Connection &connection : grown) {
      send(edit, std::format("disconnect {}", connection.name));
      connect(edit, connection);
    }
  }

  // A graph splits beside itself into a copy showing what it shows from where it is, in
  // a panel of its own at the side given, or in the middle as a tab of its own panel. It
  // brings no terminal, so the desk keeps one terminal tab.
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
    const Copy copy =
        add_copy(edit, graph, graphs_port, edit.desk.graphs->back()->name(), true);
    seat_or_join(edit, copy.content, panel, panel, side);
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
    if (chain_port == terminals_port)
      drop_drafts(edit, chained);
    remove_seated(edit, room_in(view, finder.empty() ? content : finder));
    if (!finder.empty())
      send(edit, std::format("node remove keep {}", finder));
    send(edit, std::format("node remove keep {}", content));
    for (const std::string &line : closing)
      send(edit, line);
  }

  // The words typed in each conversation's tab a terminal folding into another held,
  // moved to the file the one taking the tab keeps them in, which reads it as the tab
  // comes, so they go where the tab goes; where that one keeps some already, its own
  // stay.
  static void hand_drafts(Edit &edit,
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
      if (const std::size_t chat = number<std::size_t>(each); chat > 0) {
        const std::filesystem::path going = from.draft(chat);
        const std::filesystem::path coming = to.draft(chat);
        if (listed(kept, going) && !listed(there, coming))
          edit.call.files().rename(going.string(), coming.string());
      }
  }

  // The words a terminal going kept typed in its tabs go first, so a terminal later given
  // its name, as a split's next terminal2, never reads them back as its own (A03); one
  // that cannot go refuses the line, before anything else went. Undo brings the terminal
  // back without them, as it keeps nothing in .vulpen/.
  void drop_drafts(Edit &edit, std::string_view terminal) const {
    if (!edit.desk.terminals)
      return;
    for (const VP_VIEW::Terminal *const each : *edit.desk.terminals)
      if (const std::filesystem::path &folder = each->drafts();
          each->name() == terminal && !folder.empty())
        for (const std::string &name : edit.call.files().list(folder.string()))
          if (!name.ends_with('/'))
            edit.call.files().remove((folder / name).string());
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
      const std::string nest = std::format("{}.", short_name(edit.desk.parent));
      each.name = free_name(edit,
                            edit.desk.nested() && each.name.starts_with(nest)
                                ? std::string_view(each.name).substr(nest.size())
                                : std::string_view(each.name));
      connect(edit, each);
    }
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
    const std::string showing = terminal.chat_line(chat);
    std::vector<std::string> rest = chats_held(edit.view(), terminal);
    std::erase(rest, std::to_string(chat));
    const bool typed_here = edit.desk.typed && edit.desk.typed->focus == leaving;
    const std::string took = add_terminal(edit, terminal, panel, target, side);
    send(edit, std::format("param set {} {} {}", took, on_param, chats_alone));
    send(edit, chats_line(leaving, rest));
    send(edit, chats_line(took, {std::to_string(chat)}));
    // As a press on the tab sends it, to the view current, whose conversation it is, once
    // the terminals bound anew hold their tabs as these lines left them: sent now, it
    // would reach the one the tab left, which still held it.
    edit.later.showing = {.line = showing, .binds = edit.desk.binds};
    if (typed_here)
      send(edit, std::format("focus {}", took));
  }

  // A copy of the terminal, holding no conversation's tab, in a panel of its own beside
  // the target, its prompt showing where the graph the terminal's shows is. Returns its
  // node in the chain.
  std::string add_terminal(Edit &edit,
                           const VP_VIEW::Terminal &terminal,
                           const std::string &panel,
                           const std::string &target,
                           std::string_view side) {
    if (std::ranges::count_if(*edit.desk.terminals, [&](const VP_VIEW::Terminal *seated) {
          return edit.desk.owns(seated->name());
        }) >= static_cast<std::ptrdiff_t>(most_terminals))
      throw std::runtime_error(std::format(
          "{} seats {} terminals at most; panel close takes an added one away",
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
    seat_new(edit, copy.content, panel, target, side);
    if (placed) {
      send(edit, std::format("disconnect {}", placed->name));
      placed->to.push_back({copy.node, std::string(place_port)});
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
    const bool alone = holds_chats_alone(edit.view(), terminal);
    const std::string took = add_terminal(edit, terminal, panel, panel, side);
    if (alone)
      send(edit, std::format("param set {} {} {}", took, on_param, on_window));
    send(edit, std::format("focus {}", took));
  }

  // Its copies param names what its node holds beyond its own, as the line that ran left
  // it: a rebuild of this part, which forgets what it added, reads there that they are
  // copies still, so a terminal dropped on another hands it its tabs and goes rather than
  // joining it in a stack. In the line's own step, so an undo takes both back. Not while
  // a kind its desk adds back is on its way, as those nodes are its own once it binds.
  // Its other params say what is so as that line left it (keep_current).
  void name_added(VP::Call &call) override {
    Edit edit = edit_of(call);
    keep_current(edit);
    if (!_desk.nested() || !_desk.manifest || _gaining > 0)
      return;
    const VP::View &view = edit.view();
    const std::string own = _desk.parent + ".";
    std::vector<std::string> copies;
    for (const VP::Node &node : view.nodes)
      if (node.name.starts_with(own) && parent_of(node.name) == _desk.parent &&
          !_desk.in_manifest(node.name))
        copies.push_back(node.name.substr(own.size()));
    const std::string named = joined_names(copies);
    if (named == held_param(view, _desk.docking, copies_param))
      return;
    send(edit,
         copies.empty()
             ? std::format("param unset {} {}", _desk.docking, copies_param)
             : std::format("param set {} {} {}", _desk.docking, copies_param, named));
  }

  // A press into a graph brings its terminal's tab to the front, as the lines typed there
  // go to that graph; its panel stays hidden if a person hid it.
  void front_terminal(VP::Cook &frame) {
    const std::string terminal = _desk.terminal_of(_focus_seen);
    if (terminal.empty() || !_desk.owns(terminal))
      return;
    if (const std::optional<Holder> holder = holder_of(frame.view(), terminal))
      for (const std::string &line : fronts(frame.view(), *holder))
        frame.commands().send(std::format("{}: {}", _desk.view_name, line));
  }

  // A deck the docking part added goes, with the panel holding it, as an editor it added
  // does.
  void remove_deck(Edit &edit, const std::string &deck) {
    remove_seated(edit, deck);
    send(edit, std::format("node remove keep {}", deck));
  }

  // The panel holding alone the content whose room the node takes goes, the dock seating
  // it giving its other half its place, or from a stack the stack goes, leaving its
  // panel, or the stack it is in, as of three tabs, the content beside it (F-383).
  void remove_seated(Edit &edit, std::string_view node) {
    const VP::View &view = edit.view();
    const VP::Connection *const area = feeding(view, node);
    const std::string room = area ? area->from.node : std::string();
    const std::string port = area ? area->from.port : std::string();
    if (room.ends_with(bar_node) && port == rest_port) {
      const std::string panel = room.substr(0, room.size() - bar_node.size());
      leave(edit, panel);
      send(edit, std::format("node remove keep {}", panel));
    } else if (room.ends_with(switch_node)) {
      let_go(edit,
             room.substr(0, room.size() - switch_node.size()),
             port == half_ports[1] ? 1 : 0);
    }
  }

  // What a connection fed, at the node given, it now feeds at the endpoint given, named
  // for what it now seats.
  void
  reseat(Edit &edit, VP::Connection connection, std::string_view node, VP::Endpoint to) {
    std::ranges::replace_if(
        connection.to, [&](const VP::Endpoint &end) { return end.node == node; }, to);
    const std::string_view seated =
        std::string_view(to.node).substr(0, to.node.rfind('.'));
    connection.name = free_name(edit, short_name(seated));
    connect(edit, connection);
  }

  // The name wanted, or with a number after it while a connection has it; a nested
  // docking's named for the node it sits in too, as cli.graph-tabs inside ide.desks.cli,
  // so the connections of two nodes' dockings never meet, as two desks'.
  std::string free_name(Edit &edit, std::string_view wanted) const {
    const VP::View &view = edit.view();
    const std::string base =
        edit.desk.nested() ? std::format("{}.{}", short_name(edit.desk.parent), wanted)
                           : std::string(wanted);
    std::string name = base;
    for (std::size_t count = 2; named(view, name); ++count)
      name = std::format("{}-{}", base, count);
    return name;
  }

  void connect(Edit &edit, const VP::Connection &connection) {
    std::string line =
        std::format("connect {} {}", connection.name, connection.from.text());
    for (const VP::Endpoint &to : connection.to)
      line += ' ' + to.text();
    send(edit, line);
  }

  // Each line on its own view, whichever view the line that ran the command addressed.
  void send(Edit &edit, std::string_view line) {
    edit.call.commands().send(std::format("{}: {}", edit.desk.view_name, line));
  }

  VP::Command _move;
  VP::Command _grab;
  VP::Command _lines;
  VP::Command _hide;
  VP::Command _show;
  VP::Command _focus;
  VP::Command _maximize;
  VP::Command _close;
  VP::Command _close_force;
  VP::Command _list_command;
  // What its lines read of it, which none of them writes (Desk.h).
  Desk _desk;
  // Where the view's manifest is, watched, and its text as read last.
  std::string _manifest;
  VP::File _manifest_file;
  std::string _written_text;
  VP_VIEW::Items *_buttons = nullptr;
  VP_VIEW::Items _own_buttons; // a panel each it seats, as the last hands them on
  // The buttons of each kind it seats several of, which panel list lists.
  Kinds _listed;
  // The node whose tabs each panel seated holds, by the panel, as its buttons were
  // written, so a list names a graph or a terminal by where it is.
  std::map<std::string, std::string, std::less<>> _held_by;
  // The list panel list opened, as the last of the dockings hands it out.
  List _list;
  std::uint64_t _cooks = 0;
  // The dockings before it, as its host connects them, and those it hands on; whether it
  // is the last, which registers the panel commands.
  const VP_VIEW::Dockings *_before = nullptr;
  VP_VIEW::Dockings *_dockings = nullptr;
  std::string _keys_were; // the docking that had the keys last, by its name
  bool _head = true;
  std::string _focus_seen;   // the node in focus as the frame before found it
  bool _focus_known = false; // whether a focus was seen since this part bound
  // The panel framed, as the focus it was found for and the panels as seated then; none
  // found for yet after a rebuild, or since the panels were seated anew.
  std::optional<std::string> _framed_for;
  std::optional<std::size_t> _framed;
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
  const VP_VIEW::Rect *_area = nullptr;
  Later _later; // what the lines so far left for its frames
  // What it hands the nodes drawing over its panels: its seats, and what the pointer
  // does over them.
  VP_VIEW::Seats *_seats = nullptr;
  std::vector<Seam> _seams; // and the seams between them
  // The kinds of panel its panels param lists, all its kinds param does while it lists
  // none; the binds
  // left in which nodes new inside its node are its own, as lines adding a kind back add
  // them; and the nodes inside its node as the last bind found them.
  std::vector<std::string> _panels;
  std::uint32_t _gaining = 0;
  std::vector<std::string> _inside;
  // The seam a drag moves, and its ratio as the split works it out from the pointer, held
  // until let go and kept until the rebuild that sets it.
  struct Slid : Seam {
    bool held = true;
  };
  std::optional<Slid> _slid;
  // The area and the font's cell the panels were seated for; none until a frame seats
  // them, and after a rebuild.
  struct Laid {
    glm::ivec2 offset;
    glm::uvec2 extent;
    glm::uvec2 cell;
    bool operator==(const Laid &) const = default;
  };
  std::optional<Laid> _laid_out;
  std::uint32_t _shown_size = 1; // the bar above the area: its size while it showed last
  glm::vec2 _pointer{};
  bool _pressing = false;  // the left button is down, as events said
  VP_VIEW::Grabbed _given; // the node a line gave the pointer last
};

} // namespace

VP_OPERATOR(Docking);
