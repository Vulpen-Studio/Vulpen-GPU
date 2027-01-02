// The docking part's operator: it binds and cooks, lays the docks out, follows a seam
// held, and answers the panel lines. Their rules are functions over what a line may read
// (Desk.h), by its edits (Edit.h): Room.h, Seating.h, Copies.h, Showing.h and Moves.h.
// The menubar's buttons are Buttons.h's, the list one opens List.h's, and what hides as
// it empties Sweep.h's.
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
#include "Copies.h"
#include "Buttons.h"
#include "Desk.h"
#include "Docks.h"
#include "Edit.h"
#include "Kept.h"
#include "List.h"
#include "Moves.h"
#include "Places.h"
#include "Room.h"
#include "Seating.h"
#include "Showing.h"
#include "Sweep.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Chains.h"
#include "shared/Connections.h"
#include "shared/Halves.h"
#include "shared/Panels.h"
#include "shared/Presented.h"

#include <algorithm>
#include <array>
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

// And a docking's, as a desk each holds one: the last of their chain answers the panel
// commands.
constexpr std::string_view dockings_port = "dockings";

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
    _dockings = &join_chain<VP_VIEW::Dockings>(node, dockings_port, this);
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
    _desk.every_kind = split_names(node.param<std::string>(kinds_param, ""));
    follow_panels(view,
                  node.sets(panels_param)
                      ? split_names(node.param<std::string>(panels_param))
                      : _desk.every_kind);
    _area = &node.input<VP_VIEW::Rect>("area");
    _desk.font = &node.input<VP_VIEW::Metrics>(font_port);
    _seats = &node.output<VP_VIEW::Seats>("seats"); // which its next cook lays out
    _laid_out.reset(); // a rebuild may have moved every panel
    _sweep.rebuilt();
    _slid.reset(); // its ratio set, as the drag let go of it sent it
    _framed_for.reset();
  }

  // The panel commands, which only the last of the dockings registers, for every docking
  // it was handed and itself.
  void register_commands(VP::Bind &node) {
    _move = node.command("panel move <node> <node> <value> [<value>]",
                         "moves a panel beside another, at its left, right, top or "
                         "bottom, or beside a dock, every panel it seats, in a quarter "
                         "of its room, or merges it into one of its kind, middle, every "
                         "tab it holds going there: a terminal a split added holding "
                         "conversations' tabs alone, or pins, hand theirs to the "
                         "terminal or pins there and go, and any other joins it in a "
                         "stack, its tab its own; at an edge, of a panel holding "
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
                         "and as the target, means that panel; a last word naming a tab "
                         "of the panel, as its strip does, a conversation by its "
                         "number, a file by its path, takes that tab alone, shown or "
                         "not, into the middle too, where it stands last, as a drag of "
                         "it does; all takes every tab, at an edge too, as a drag of "
                         "the strip beside its tabs; and one more than 0 and less than "
                         "1 is the share of the room the one moved takes beside, as "
                         "hosted.log's lines give a desk's");
    _lines = node.command("panel lines <node>",
                          "answers the panel move lines that put what the panels beside "
                          "a panel hold where it is now, from that panel holding it all, "
                          "naming only what they hold, as hosted.log keeps the desks "
                          "beside each other for the next start; given a node a panel "
                          "holds, as a desk, means that panel and keeps that node where "
                          "it is; one saying so when nothing is beside it");
    _grab = node.command("panel move grab <node> [<value>]",
                         "the pointer takes a panel, or the node one holds, while the "
                         "left button is held, as a project tab dragged off the menubar "
                         "gives it its desk, and a strip dragged beside its tabs its "
                         "panel; or the tab of it named, as one dragged off its strip: "
                         "letting go sends the panel move that puts it there; answers "
                         "nothing, as a drag sends it");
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
    _tab_next = node.command("panel tab next",
                             "shows the tab after the one shown in the panel with the "
                             "keys, whatever its kind, as a press on that tab does, and "
                             "after the last the first");
    _tab_previous = node.command("panel tab previous",
                                 "shows the tab before the one shown in the panel with "
                                 "the keys, and before the first the last");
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
        _desk.manifest->nodes.push_back(*view.node(name));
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
    bool pressed = _pressing;
    for (const VP::Event &event : frame.input().events()) {
      follow(frame, event, cell);
      pressed = pressed || _pressing;
    }
    // A grab is of a press that held as this frame began, or came in it.
    if (std::exchange(_grabbing, false) && pressed)
      ++_given.count;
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
    _sweep.sweep(frame, _desk);
    hand_out(frame, cell);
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
    const VP::Node *const node = view.node(root->from.node);
    if (!node || param_value(*node, "seam") != "yes")
      return;
    const std::string_view size = param_value(*node, "size");
    parting.rows = size.empty() ? 1u : VP::number_in<std::uint32_t>(size).value_or(0);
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
  // panel holding the node in focus, whether its list shows, and what a line gave the
  // pointer (RV11).
  void hand_out(VP::Cook &frame, glm::uvec2 cell) {
    _seats->area = *_area;
    _seats->cell = cell;
    _seats->framed = focused(frame.view());
    _seats->listing = _list.shows();
    _seats->grab = _given;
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
    _own_buttons.write(_desk, view, _panels);
    if (!_head && _own_buttons.items() != *_buttons)
      *_buttons = _own_buttons.items();
  }

  // A dock's half that seats no panel, as its desk left one out, gets no room, its other
  // half all of it, as a hide gives it, its ratio kept for a panel coming back there. But
  // one whose other half a person hid stays so, and hides in the dock above it, whose
  // other half takes the room, so no panel hidden comes up as the one beside it goes.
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
      std::optional<Seating> none =
          Seating{.split = seam.split,
                  .half = empty,
                  .ratio = cut_written(*now, seam.split)->ratio};
      if (first == seats(*now, seam.split, half_ports[1]) || none->gives_none(empty))
        continue;
      if (_desk.put_away(*now, *none, 1 - empty))
        none = hiding(*now, seam.split);
      if (none)
        frame.commands().send(std::format(
            "{}: {}", _desk.view_name, _desk.hides_line(none->split, none->half)));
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
    const VP::Node *const node = view.node(end.node);
    if (!node || end.port != area_port)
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
      const std::uint32_t rows =
          VP::number_in<std::uint32_t>(param_value(*node, "size")).value_or(0);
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
           .listed = static_cast<std::size_t>(node - view.nodes.data()),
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
  // following the pointer reads of that panel in its seats: what to give the keys, as
  // what the panel holds is then. A press that takes a seam or a mark drags nothing else,
  // so no grab is of it.
  void follow(VP::Cook &frame, const VP::Event &event, glm::uvec2 cell) {
    using On = VP_VIEW::Pressed::On;
    if (event.kind == VP::Event::Kind::pointer) {
      _pointer = event.at;
      if (_slid && _slid->held) {
        // As the split keeps it, so a desk beside another dragged shut keeps its way
        // back, which its project tab shows but gives no room, and a desk's seam stops
        // a cell short of the next, as the split reads the view; over the room it has
        // now, as the window may take another size or zoom since the press.
        if (const auto now = std::ranges::find(_seams, _slid->split, &Seam::split);
            now != _seams.end())
          static_cast<Seam &>(*_slid) = *now;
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
      const VP_VIEW::Pressed pressed =
          event.down ? VP_VIEW::pressed(*_seats, _pointer) : VP_VIEW::Pressed{};
      _pressing = event.down && (pressed.on == On::nothing || pressed.on == On::strip);
      if (!event.down && _slid) {
        _slid->held = false;
      } else if (pressed.on == On::seam) {
        _slid = Slid{_seams[pressed.at]};
      } else if (pressed.on == On::strip) {
        Seated &seated = _desk.laid_out[pressed.at];
        seated.reader = _desk.keys_for(frame.view(), seated.panel);
        _seats->seated[pressed.at].reader = seated.reader;
      }
    } else if (event.kind == VP::Event::Kind::focus && !event.down && _slid &&
               _slid->held) {
      // The window lost the focus with the seam held: the split puts it back, and so do
      // the panels beside it.
      _slid.reset();
      seat_all(frame.view(), cell);
    }
  }

  // The panel shown whose content holds the node in focus, found again only as the focus
  // moves or the panels are seated anew, so a frame allocates nothing for it; none while
  // no node has the focus, or none of its host's typed reaches it.
  std::optional<std::size_t> focused(const VP::View &view) {
    if (!_desk.typed || (_framed_for && *_framed_for == _desk.typed->focus))
      return _desk.framed;
    _framed_for = _desk.typed->focus;
    _desk.framed.reset();
    for (std::size_t at = 0; at < _desk.laid_out.size() && !_desk.typed->focus.empty();
         ++at)
      if (_desk.laid_out[at].area.extent.x != 0 &&
          _desk.laid_out[at].area.extent.y != 0 &&
          holds(view, _desk.laid_out[at].panel, _desk.typed->focus))
        _desk.framed = at;
    return _desk.framed;
  }

  // Each answers once it worked (RV10), here or where it found what to say, as focus
  // shows a panel on its way.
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
      // With no docking shown the line comes here, to the one seating the desks, which
      // knows no kind of a desk's: perform mode leaves the dock no room, and F2 there
      // read as if the terminal were gone.
      if (&docking == this && !shown() && panel.find('.') == std::string::npos &&
          std::ranges::none_of(
              _desk.laid_out, [&](const Seated &seated) { return seated.kind == panel; }))
        throw std::runtime_error(
            std::format("no {} panel takes the keys while the dock has no room, as in "
                        "perform mode: mode edit shows the dock again",
                        panel));
      docking.focus(call, panel);
    } else if (call.is(_tab_next) || call.is(_tab_previous)) {
      docking.show_beside(call, call.is(_tab_previous));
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
    call.reply(::move(edit));
  }
  void lines(VP::Call &call, const std::string &panel) override {
    Edit edit = edit_of(call);
    ::lines(edit, panel);
  }
  void hide(VP::Call &call, const std::string &panel) override {
    Edit edit = edit_of(call);
    keep_current(edit);
    hide_panel(edit, panel);
  }
  void show(VP::Call &call, const std::string &panel) override {
    Edit edit = edit_of(call);
    ::show(edit, panel);
  }
  void maximize(VP::Call &call, const std::string &panel) override {
    Edit edit = edit_of(call);
    ::maximize(edit, panel);
  }
  void focus(VP::Call &call, std::string_view word) override {
    Edit edit = edit_of(call);
    ::focus(edit, word);
  }
  void show_beside(VP::Call &call, bool previous) override {
    Edit edit = edit_of(call);
    ::show_beside(edit, previous);
  }
  void close(VP::Call &call, const std::string &panel, bool force) override {
    Edit edit = edit_of(call);
    keep_current(edit);
    close_panel(edit, panel, force);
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
    return _own_buttons.items();
  }

  VP_VIEW::Items listed(std::string_view kind) const override {
    return _own_buttons.listed(_desk, kind);
  }

  bool holds_keys() const override {
    return _desk.typed && !_desk.typed->focus.empty() && _desk.owns(_desk.typed->focus);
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

  // The pointer takes a panel, or the one holding the node, while the press that sent the
  // line holds, and a drop moves it, so a project tab dragged off the menubar moves its
  // desk: asked of the node following the pointer, in its seats, by this part's next
  // cook, which knows whether a press is held. Of a panel of several tabs the one named
  // goes alone, and with none named every tab; a panel of one goes as it is. Refused for
  // a node no panel it seats is or holds, and for a tab the panel holds none of.
  void grab(VP::Call &call, const std::string &node) override {
    const VP::View &view = *call.view(_desk.view_name);
    const VP::View &top = *call.view("");
    const std::optional<Holder> holder = holding(view, node);
    const std::string &panel = holder ? holder->panel : node;
    if (std::ranges::find(_desk.laid_out, panel, &Seated::panel) == _desk.laid_out.end())
      throw std::runtime_error(std::format(
          "{} is in no panel {} seats; ls lists the nodes", node, _desk.docking));
    const std::optional<Content> held = content_of(view, panel);
    const std::vector<std::string> tabs =
        held && !holder ? _desk.words_of(view, top, *held) : std::vector<std::string>();
    std::string word;
    if (call.arguments().size() > 1)
      word = VP::unquoted(call.arguments()[1]);
    if (!word.empty() && std::ranges::find(tabs, word) == tabs.end())
      throw std::runtime_error(
          std::format("{} holds no tab {}; it holds {}", panel, word, VP::joined(tabs)));
    const bool one = !word.empty() && tabs.size() > 1;
    _given = {.panel = panel,
              .node = node,
              .word = one               ? VP::quoted(word)
                      : tabs.size() > 1 ? std::string(every_tab)
                                        : std::string(),
              .splits = one || (tabs.size() < 2 && _desk.splits(view, top, panel)),
              .count = _given.count};
    _grabbing = true;
  }

  // Its copies param names what its node holds beyond its own, as the line that ran left
  // it: a rebuild of this part, which forgets what it added, reads there that they are
  // copies still, so one holding conversations' tabs alone, dropped on another, hands it
  // its tabs and goes. In the line's own step, so an undo takes both back. Not while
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

  VP::Command _move;
  VP::Command _grab;
  VP::Command _lines;
  VP::Command _hide;
  VP::Command _show;
  VP::Command _focus;
  VP::Command _tab_next;
  VP::Command _tab_previous;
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
  Buttons _own_buttons; // of the panels it seats, which the last hands on
  // The list panel list opened, as the last of the dockings hands it out.
  List _list;
  std::uint64_t _cooks = 0;
  // The dockings before it, as its host connects them, and those it hands on; whether it
  // is the last, which registers the panel commands.
  VP_VIEW::Dockings *_dockings = nullptr;
  std::string _keys_were; // the docking that had the keys last, by its name
  bool _head = true;
  Sweep _sweep;
  std::string _focus_seen;   // the node in focus as the frame before found it
  bool _focus_known = false; // whether a focus was seen since this part bound
  // The focus the panel framed was found for; none after a rebuild, or since the panels
  // were seated anew.
  std::optional<std::string> _framed_for;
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
  // The left button is down, as events said, and its press took no seam and no mark.
  bool _pressing = false;
  VP_VIEW::Grabbed _given; // what a line gave the pointer last
  bool _grabbing = false;  // and that line came since the last cook
};

} // namespace

VP_OPERATOR(Docking);
