// The graph part's operator: a class in the unnamed namespace, so that two copies of the
// part never clash, which keeps its methods to one file. It holds what a person's hand,
// keys and lines do to the graph; what each of those reads or sets stands in the headers
// beside it.
#include "Graph.h"
#include "Stateless.h"

#include "runtime/View.h"
#include "shared/Chains.h"
#include "shared/Connections.h"
#include "shared/PanZoom.h"
#include "shared/Presented.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <filesystem>
#include <format>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

// "I am the true vine, and my Father is the husbandman." John 15:1

void Graph::bind(VP::Bind &node) {
  _area = &node.input<VP_VIEW::Rect>("area");
  _font = &node.input<VP_VIEW::Metrics>("font");
  _typed = &node.input<VP_VIEW::Typed>("typed");
  _name = node.name();
  _view = node.view_name();
  _inside = node.param<std::string>("inside", "");
  _project = node.sets(project_param)
                 ? std::optional(node.param<std::string>(project_param))
                 : std::nullopt;
  _kind = node.param<std::string>(kind_param, std::string(own_kind));
  // The pins part of its desk's output panel, which graph pin adds an image to; none in
  // a graph of no desk.
  _pins = node.param<std::string>("pins", "");
  if (_panes.name(split_names(VP::unquoted(node.param<std::string>(previews_param, "")))))
    _level.lay_anew();
  _interact = node.param<std::string>(interact_param, "");
  if (_panes.lend(node.param<std::string>(stand_ins_param, "")))
    _level.lay_anew(); // a lone stage given no range draws alone, or shows its rows
  _relations = &node.input<VP_VIEW::Relations>("relations");
  _git = connected(node.view(), _name, "git") ? &node.input<VP_VIEW::GitStatus>("git")
                                              : nullptr;
  _layers = node.sets("relations") ? layers_of(node.param<std::string>("relations"))
                                   : every_layer;
  _buttons = &node.output<VP_VIEW::Items>("layers");
  _tip = &node.output<VP_VIEW::Items>("tip");
  _tip_place = &node.output<VP_VIEW::Rect>("tip-place");
  _heating.bind(node);
  _manifest_path.clear(); // as a bind closes what a cook opened
  _manhattan =
      !node.sets("manhattan") || manhattan_of(node.param<std::string>("manhattan"));
  _isolate = VP::unquoted(node.param<std::string>("isolate", ""));
  // Unset, a level shows its own boxes, and boxes isolated what they use outside them.
  _extras = node.sets("extras") ? extras_of(node.param<std::string>("extras"))
                                : !_isolate.empty();
  write_bar();
  _tab.bind(node);
  _here = &node.output<VP_VIEW::Place>("here");
  chain(node);
  _drawing.bind(node);
  _pan = node.value<glm::vec2>("pan");
  _zoom = node.value<float>("zoom");
  _spacing = node.value<float>("spacing");
}

// The buttons along the graph's bottom, written as the node binds and anew only as what
// three of them say or send changes, so a frame allocates nothing for them: isolate's
// names the boxes selected, the table's its next column, and the steps' how many.
void Graph::write_bar() {
  buttons(*_buttons, _layers, _view, _name);
  heat_buttons(*_buttons, _heating, _view, _name);
  VP_VIEW::Item isolate = isolate_button(!_isolate.empty(),
                                         joined_names(_level.selected_named()),
                                         _level.shown(),
                                         _view,
                                         _name);
  look_buttons(*_buttons, _manhattan, _extras, std::move(isolate), _view, _name);
  _bar_selected.assign(_level.selection().begin(), _level.selection().end());
  _bar_read = _heating.read;
  _bar_stale = false;
}

// The graphs before it come through a connection to its before, when one brings them, and
// it hands them on with itself; the last of the chain, whose graphs no graph node's
// before takes, registers the graph's commands for them all.
void Graph::chain(VP::Bind &node) {
  _head = chain_next(node.view(), _name, graphs_port).empty();
  _graphs = &join_chain<VP_VIEW::Graphs>(node, graphs_port, this);
  if (_head)
    _commands.bind(node);
}

// The graph the chain's lines act on, as chain_target picks it: the one in focus, or
// whose terminal is, or the one of those in focus last, of the desk shown, else that
// desk's first; none while that desk left its graph out, which the commands refuse.
template <class Find>
VP_VIEW::Graph *Graph::target(const Find &view_of, std::string_view current) {
  return chain_target(
      *_graphs,
      [&](std::string_view focus) { return focused_graph(focus); },
      {_typed->focus, _last},
      view_of,
      current);
}

// The current view, where the terminals' lines go, the start view too, or
// the folder the relations part reads in its place, until a view is switched to. The keys
// once it is known, and before it is read for the frame, as a removal changes it.
void Graph::cook(VP::Cook &frame) {
  if (_head) {
    share(frame);
    if (focused_graph(_typed->focus))
      _last = _typed->focus;
    // Read by the menus, whose lines the terminal of that graph runs, from its place: the
    // last's while the desk shown holds none.
    const VP_VIEW::Graph *const shown =
        target([&](std::string_view name) { return frame.view(name); },
               frame.commands().current());
    if (const VP_VIEW::Place &at = (shown ? shown : this)->place();
        _here->folder != at.folder || _here->graph != at.graph ||
        _here->linked != at.linked)
      *_here = at;
  }
  _lines = frame.commands().done();
  // As its project param says, so a desk's graph keeps its place while another's view is
  // current.
  const std::string shown(
      desk_view([&](std::string_view name) { return frame.view(name); },
                _project,
                frame.commands().current(),
                _level.shown()));
  const bool folder = !_relations->folder.empty();
  if (_tab.unnamed() || shown != _level.shown()) {
    // While the param names a folder, which the folder read lags as a reading comes after
    // the line unsetting it.
    if (!_tab.unnamed() && !_relations->asked.empty())
      going().show_view(frame);
    show(shown);
  }
  if (_panes.show(entries_view(_project, shown)))
    _level.lay_anew();
  const VP::View *const beside = frame.view(shown);
  if (_places.read(frame,
                   folder   ? std::filesystem::path(_relations->top)
                   : beside ? beside->file.parent_path()
                            : std::filesystem::path())) {
    _level.lower_all();
    _level.lay_anew();
  }
  _places.follow(frame.files());
  follow_panes(frame);
  if (_held_select)
    send_select(frame.commands(), _level, *std::exchange(_held_select, std::nullopt));
  for (const VP::Event &event : _typed->to(_name))
    if (event.kind == VP::Event::Kind::key && event.name == "control")
      _control = event.down;
    else if (event.kind == VP::Event::Kind::key && event.name == "shift")
      _shift = event.down; // as the window says too, in this order for a key with it
    else if (event.kind == VP::Event::Kind::key && event.down)
      key(frame, event.name);
  const VP::View *const edited = folder ? &_relations->tree : frame.view(shown);
  const VP::View *const flat = folder ? &_relations->tree : frame.unfolded(shown);
  _now.edited = edited;
  _now.flat = flat;
  _now.hosted.clear();
  for (std::size_t child = 0; edited && !folder && child < edited->children.size();
       ++child)
    _now.hosted.push_back(frame.view(edited->children[child].name));
  _now.ports = folder ? std::span<const VP::NodePort>() : frame.ports(shown);
  _now.inside = _inside;
  _now.folder = _relations->folder;
  _now.top = _relations->top;
  _now.changes = _relations->changes;
  _now.git = _git ? _git->changes : 0;
  _now.extras = _extras;
  _now.isolate = _isolate;
  follow_manifest(frame,
                  folder   ? manifest_in(_relations->tree)
                  : edited ? edited->file
                           : std::filesystem::path());
  if (_extras != _level.source().extras)
    keep_places(frame);
  if (!(_now == _level.source()))
    build(frame.files(), edited, flat);
  else if (_tab.lags(*_relations))
    _tab.follow(*_relations, _level, edited, flat);
  _tab.name(frame, {_view, _name, _kind, *_relations, _level});
  const glm::uvec2 cell = _font->font.base;
  const bool room = edited && flat && _area->extent.x != 0 && _area->extent.y != 0 &&
                    cell.x != 0 && cell.y != 0 && _font->font.cell.x != 0;
  if (room) {
    _eye.follow_area(_area->extent);
    _eye.follow_font(static_cast<float>(_font->font.cell.x) /
                         static_cast<float>(_font->font.base.x),
                     glm::vec2(_area->extent));
  }
  // What the boxes show under their rows, before they are laid out for it, room or not,
  // so the layout and the commands read this frame's images and rows (C02).
  if (_panes.follow_made(folder ? std::span<const VP::NodePort>()
                                : frame.ports(_level.shown())))
    _level.lay_anew();
  if (_panes.follow_code(frame, _level.shown()))
    _level.lay_anew();
  const auto lay_out = [&] {
    if (room && (!_level.laid() || cell != _level.cell()))
      _level.lay_out(
          _places.arranged(),
          _panes.shows(_level.boxes(),
                       beside ? beside->file.parent_path() : std::filesystem::path()),
          glm::uvec2(_scrolled),
          cell);
  };
  lay_out();
  if (room && _eye.due(_area->extent))
    look(frame);
  follow_menu();
  // A press may send a line that edits the view shown, as open does the ide's own, or
  // closes it; the boxes, built from the view before, stay until the next frame.
  for (const VP::Event &event : frame.input().events())
    follow(frame, room, event);
  lay_out(); // as a drag placed a box
  frame.set(_pan, _eye.look().pan);
  frame.set(_zoom, _eye.zoom());
  frame.set(_spacing, static_cast<float>(line_spacing));
  if (room) {
    _hovered = sight().under(_pointer);
    hand(frame);
    curves_under(_pointer);
    _heating.weigh(frame,
                   _level.boxes(),
                   _level.shown(),
                   _relations->folder,
                   folder ? std::string_view(_relations->top) : std::string_view());
    if (_bar_stale || _bar_read != _heating.read ||
        !std::ranges::equal(_level.selection(), _bar_selected))
      write_bar();
    const Scene scene{.area = *_area,
                      .eye = _eye,
                      .level = _level,
                      .panes = _panes,
                      .heating = _heating,
                      .sight = sight(),
                      .glyph_width = static_cast<float>(_font->font.cell.x),
                      .interact = _interact,
                      .layers = _layers,
                      .manhattan = _manhattan,
                      .hovered = _hovered,
                      // While nothing but a corner is dragged.
                      .corners = _hovered.box != no_box && (!_grab || _grab->corner) &&
                                 !_dragging && !_select_from,
                      .divided = _grab && _grab->divider ? _grab->box : no_box,
                      .swept = _select_from ? select_box(*_select_from) : VP_VIEW::Rect{},
                      .near = _hovered_curves};
    _drawing.draw(frame, scene);
    // What lies under a menu shows no tip through it.
    _tip->clear();
    *_tip_place = {};
    if (_menu_shown.empty())
      *_tip_place = write_tip(*_tip,
                              scene,
                              _relations->relations,
                              {.at = _pointer,
                               .cell = _font->font.cell,
                               .control = _control,
                               .dragging = _grab || _dragging || _select_from});
    return;
  }
  _tip->clear();
  _drawing.clear(frame);
}

// Only the last of the chain registers the graph's commands, for the graphs it was handed
// and itself: each acts on the graph in focus, or whose terminal is, or the one of those
// in focus last, refused while the desk shown holds none.
void Graph::command(VP::Call &call) {
  VP_VIEW::Graph *const shown = target(
      [&](std::string_view name) { return call.view(name); }, call.commands().current());
  if (!shown)
    throw std::runtime_error(desk_left_out(_kind, _kind));
  VP_VIEW::Graph &here = *shown;
  if (call.is(_commands.arrange))
    here.arrange(call);
  else if (call.is(_commands.find))
    here.find(call);
  else if (call.is(_commands.cd))
    here.cd(call);
  else if (call.is(_commands.show))
    here.show_path(call);
  else if (call.is(_commands.pin))
    here.pin(call);
  else if (call.is(_commands.preview))
    here.preview(call);
  else if (call.is(_commands.select))
    here.select(call);
  else if (call.is(_commands.selected))
    here.selected(call);
}

const std::string &Graph::name() const {
  return _name;
}

// What the graph shows, whichever view its line addressed, as its button sends it.
void Graph::arrange(VP::Call &call) {
  arrange_anew(call.files());
  call.reply("laid the boxes shown out anew, from the graph alone");
}

const VP_VIEW::Place &Graph::place() const {
  return _tab.place();
}

bool Graph::focused(std::string_view focus) const {
  return focus == _name || _tab.reaches(focus);
}

// The graph in focus, or whose terminal is, or the one of those in focus last, or with
// neither this one.
const std::optional<std::string> &Graph::project() const {
  return _project;
}

std::string_view Graph::kind() const {
  return _kind;
}

// The graph the focus is on, or on its terminal; none for none.
VP_VIEW::Graph *Graph::focused_graph(std::string_view focus) const {
  if (focus.empty())
    return nullptr;
  const auto found = std::ranges::find_if(
      *_graphs, [&](const VP_VIEW::Graph *graph) { return graph->focused(focus); });
  return found == _graphs->end() ? nullptr : *found;
}

void Graph::find(VP::Call &call) {
  find_box(call, _level);
}

void Graph::select(VP::Call &call) {
  select_named(call, _level);
}

void Graph::selected(VP::Call &call) {
  tell_selected(call, _level);
}

// Delete removes what is selected with what it holds, and backspace only what holds
// nothing, as remove force and remove do, each into the trash undo brings it back from.
// An arrow moves the selection a line of the ground that way. Escape lets go of the
// selection, and with none, of the focus, as the editor and the terminal do. Control with
// a selects every box. Control with z takes back the last change of where the boxes are,
// or the line a person ran after it, and with shift too does it again. h brings the graph
// home once the frame has laid the boxes out. . goes into the box selected, or the one
// under the pointer, and , up a level, shown from home.
void Graph::key(VP::Cook &frame, std::string_view key) {
  const bool chosen = !_level.selection().empty();
  if ((key == "delete" || key == "backspace") && chosen) {
    remove_selected(frame, _level, sight(), key == "delete", _closing);
    _grab.reset();
  } else if (const glm::ivec2 way = arrow_of(key); way != glm::ivec2(0) && chosen) {
    if (nudge(ground(), way)) {
      _eye.stay();
      _places.save(frame);
    }
  } else if (key == undo_key && _control) {
    undo(frame, _shift);
  } else if (key == "escape" && chosen) {
    frame.commands().send(std::format("{}: select", _level.shown()));
  } else if (key == "escape") {
    frame.commands().send("focus");
  } else if (key == PanZoom::home_key) {
    _eye.go_home();
  } else if (key == leave_key) {
    going().out(frame);
  } else if (key == enter_key) {
    go_in(frame);
  } else if (key == every_key && _control) {
    std::vector<std::string> every;
    for (const Box &box : _level.boxes().boxes)
      every.push_back(box.name);
    send_select(frame.commands(), _level, every);
  }
}

// The box selected last that has an inside, or the one under the pointer; what lies
// outside, which has none, goes up a level only by , or the wheel.
void Graph::go_in(VP::Cook &frame) {
  const std::span<const std::string> chosen = _level.selection();
  for (auto name = chosen.rbegin(); name != chosen.rend(); ++name)
    if (const std::size_t at = _level.find(*name);
        at != no_box && _level.box(at).role && going().enter(frame, at))
      return;
  if (const std::size_t at = sight().hit(_pointer); at != no_box && _level.box(at).role)
    going().enter(frame, at);
}

// Where the eye aims, once the boxes are laid out: home; from there the box a level up
// was left from, in the middle of the pointer, or of the area with the pointer out of it;
// or the box graph show asked for, again as each reading lays the level out anew, as a
// folder's files and relations come frames after its folders.
void Graph::look(VP::Cook &frame) {
  _eye.home(reach(), _area->extent);
  const Aim::Kind kind = _eye.aim().kind;
  const std::size_t at =
      kind == Aim::Kind::home ? no_box : _level.showing(_eye.aim().name);
  if (kind == Aim::Kind::left)
    _eye.forget();
  if (at >= _level.placed().size())
    return;
  const Placed &placed = _level.placed(at);
  if (kind == Aim::Kind::left) {
    _eye.focus(placed,
               inside(*_area, _pointer) ? _pointer - glm::vec2(_area->offset)
                                        : glm::vec2(_area->extent) / 2.0f);
    return;
  }
  _eye.fit(placed, _area->extent);
  if (_eye.selects())
    send_select(frame.commands(), _level, std::span(&_level.box(at).name, 1));
}

// The tab names the view, which shows from home. A selection in another view goes, and
// the boxes are built anew, as another view may have taken the place in memory of the
// one they were built from.
void Graph::show(std::string_view name) {
  _level.show(name);
  _heating.stale();
  _tab.stale();
  _eye.aim_again();
  _grab.reset();
  _select_from.reset();
  _scrolled = {};
}

// A box pressed may be one the boxes no longer hold. A level shown anew starts at home,
// and one still at home goes there again, as the relations arriving after its boxes may
// widen it or order its columns anew. A folder always shows its own inside, as the
// relations part reads a folder a level at a time; the paths past it are named from the
// folder holding it, and a view's from its folder. What isolate names counts from the top
// of the repository a folder shown is in, or from the view's folder, so the same words
// name a unit in any work tree (RP02); the boxes it leaves show from home.
void Graph::build(VP::FilePort &files, const VP::View *edited, const VP::View *flat) {
  const std::string &folder = _now.folder;
  if (_inside != _level.source().inside || folder != _level.source().folder ||
      _isolate != _level.source().isolate || _eye.kept())
    _eye.aim_again();
  _heating.stale();
  _hovered_curves.clear();
  _panes.built(folder.empty() ? flat : nullptr);
  _panning = no_box;
  Boxes boxes;
  std::filesystem::path base = _level.base();
  if (edited && flat && (folder.empty() || !flat->nodes.empty())) {
    base = folder.empty() ? edited->file.parent_path()
                          : std::filesystem::path(folder).parent_path();
    boxes = boxes_of(*edited,
                     *flat,
                     folder.empty() ? _inside : flat->nodes.front().name,
                     _relations->relations,
                     _now.hosted,
                     base,
                     !folder.empty(),
                     folder.empty() ? strays_of(files, *edited, _inside)
                                    : std::vector<std::string>(),
                     _now.ports,
                     _git,
                     _extras,
                     named_of(split_names(_isolate),
                              folder.empty() ? base : std::filesystem::path(_now.top)),
                     _manifest ? manifest_rows(files.text(*_manifest)) : ManifestRows());
  }
  _level.build(_now, std::move(boxes), std::move(base));
  _bar_stale = true; // a folder's boxes are named another way than a view's
  _tab.stale();
  _tab.follow(*_relations, _level, edited, flat);
  _grab.reset();
}

// The top left and the bottom right of what the graph draws, on the ground: its boxes,
// and the wires of the layers shown, whose channels run above, below and beside the
// boxes; none without a box. The manifest's box beside others counts as wide as it is
// but only as far down as the smallest it may be made, unless they reach farther, and
// its wires not at all: it lists every word the view says, some forty rows of a project
// with a camera, and fitted whole it left the nodes too small to read.
std::optional<std::pair<glm::vec2, glm::vec2>> Graph::reach() const {
  const std::span<const Placed> placed = _level.placed();
  if (placed.empty())
    return std::nullopt;
  std::size_t listing = no_box;
  for (std::size_t at = 0; placed.size() > 1 && at < placed.size(); ++at)
    if (_level.box(at).lines)
      listing = at;
  glm::vec2 low(placed[listing == 0 ? 1 : 0].at);
  glm::vec2 high = low;
  for (std::size_t at = 0; at < placed.size(); ++at) {
    if (at == listing)
      continue;
    low = glm::min(low, glm::vec2(placed[at].at));
    high = glm::max(high, glm::vec2(placed[at].at + glm::ivec2(placed[at].extent)));
  }
  const std::span<const Route> routes = _level.layout().routes();
  for (std::size_t end = 0; end < routes.size(); ++end)
    if (_level.shows(end, _layers) && !_level.joins(end, listing))
      for (const glm::vec2 point :
           _level.layout().waypoints().subspan(routes[end].first, routes[end].count)) {
        low = glm::min(low, point);
        high = glm::max(high, point);
      }
  if (listing != no_box) {
    const Placed &box = placed[listing];
    low = glm::min(low, glm::vec2(box.at));
    high = glm::max(high,
                    glm::vec2(box.at + glm::ivec2(box.extent.x,
                                                  std::min(box.extent.y, box.least.y))));
  }
  return std::pair(low, high);
}

// The menu a right press asked for shows once the focus moved from where that press found
// it to another node, the menu, which takes it as it opens; it shows until the focus
// leaves it, as it gives it back once shut, so no press or key it ends on is missed.
void Graph::follow_menu() {
  if (_menu_asked && _typed->focus != *_menu_asked && _typed->focus != _name) {
    _menu_shown = _typed->focus;
    _menu_asked.reset();
  } else if (_typed->focus != _menu_shown) {
    _menu_shown.clear();
  }
}

// In the order the events came, so a press is tested where the pointer was then. With
// no view in its area it takes no press and no wheel, only where the pointer went.
void Graph::follow(VP::Cook &frame, bool room, const VP::Event &event) {
  // A press, or a key past the modifiers, ends the wait for a menu asked for, as one
  // refused never takes the focus; one that comes later only shows its tips through it.
  if (event.down && (event.kind == VP::Event::Kind::button ||
                     (event.kind == VP::Event::Kind::key && event.name != "shift" &&
                      event.name != "control")))
    _menu_asked.reset();
  if (event.kind == VP::Event::Kind::pointer) {
    if (_panning != no_box && room) {
      pan_image(event.at);
    } else if (_grab && room) {
      drag(*_grab, ground(), event.at, _shift);
    } else if (_zooming && room) {
      turn(frame, (event.at.x - _pointer.x) / PanZoom::drag_step, *_zooming);
    } else if (_dragging) {
      _eye.move(event.at - _pointer);
    }
    _pointer = event.at;
  } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
    // While a menu shows over it, each press is the menu's: it picks a word, opens the
    // words after one, or shuts it; the menu shows until the focus leaves it.
    if (!event.down && !std::exchange(_handing, false))
      release(frame, room);
    else if (event.down && _menu_shown.empty() && room && inside(*_area, _pointer))
      press(frame, event.presses);
  } else if (event.kind == VP::Event::Kind::button && event.name == "right") {
    // A menu shown already opens again in place, keeping the focus it took.
    if (event.down && room && inside(*_area, _pointer) && !_grab && !_dragging &&
        !on_interacting(_pointer))
      context(frame);
  } else if (event.kind == VP::Event::Kind::button && event.name == "middle") {
    if (!event.down)
      _zooming.reset();
    else if (room && inside(*_area, _pointer) && !_grab && !_dragging && !_select_from &&
             !on_interacting(_pointer))
      _zooming = _pointer;
  } else if (event.kind == VP::Event::Kind::wheel && room && inside(*_area, _pointer)) {
    // With control over a box's image, the image zooms about the pointer, and over the
    // manifest's lines they scroll; over an image that takes the pointer, its project
    // turns it, as the hand gives it.
    if (on_interacting(_pointer))
      return;
    if (const std::size_t at = _control ? sight().image_under(_pointer) : no_box;
        at != no_box) {
      const VP_VIEW::Rect shows = sight().pane(at);
      _panes.look(*_panes.image_in(_level.box(at)))
          .wheel(event.turn.y,
                 (_pointer - glm::vec2(shows.offset)) /
                     glm::max(glm::vec2(shows.extent), glm::vec2(1.0f)));
    } else if (const std::size_t listing =
                   _control ? sight().lines_under(_pointer) : no_box;
               listing != no_box) {
      scroll(listing, event.turn);
    } else {
      turn(frame, event.turn.y, _pointer);
    }
  } else if (event.kind == VP::Event::Kind::key && event.name == "shift") {
    _shift = event.down;
    if (_grab && room)
      drag(*_grab,
           ground(),
           _pointer,
           _shift); // locked to an axis, or let go of it, where the pointer is
  } else if (event.kind == VP::Event::Kind::key && event.name == "control") {
    _control = event.down; // the window's, whichever part has the focus
  } else if (event.kind == VP::Event::Kind::focus && !event.down) {
    // Let go while the window had no focus, which no event says.
    _shift = false;
    _control = false;
  }
}

// It takes the focus. On a box, the box drawn last over the others: a second press opens
// the file of the row pressed, or goes into the box's inside, or up a level from what
// lies outside. Any box, a node's, a view's, a file's, a folder's or what lies outside:
// shift adds it to the selection, or it is selected, unless it is already, and grabbed
// with every box selected, so a drag moves them all; one selected already shift takes out
// as it is let go where it was, so a drag with shift moves them too. On the ground, with
// shift, a select box from there to the pointer until the button is let go; without, the
// selection goes, and the graph follows the pointer until then. With control on a box's
// image, the image follows the pointer. On a box's interact toggle, the param set that
// turns it on or off, as the output panel's button sends; on the image of a box that
// takes the pointer, nothing for the graph, as its project takes the press, past the
// first, which only gives the graph the focus.
void Graph::press(VP::Cook &frame, std::uint32_t presses) {
  const bool focusing = _typed->focus != _name;
  if (focusing)
    frame.commands().send(std::format("focus {}", _name));
  if (const std::size_t at = sight().toggle_under(_pointer); at != no_box) {
    frame.commands().send(
        _level.box(at).name == _interact
            ? std::format("{}: param unset {} {}", _view, _name, interact_param)
            : std::format("{}: param set {} {} {}",
                          _view,
                          _name,
                          interact_param,
                          _level.box(at).name));
    return;
  }
  if (on_interacting(_pointer)) {
    _handing = !focusing; // its drag goes on handing, past the image, until let go
    return;
  }
  if (const std::size_t at = _control ? sight().image_under(_pointer) : no_box;
      at != no_box) {
    _panning = at; // its image goes with the pointer until let go
    return;
  }
  const bool chosen_here = !_level.selection().empty();
  const Under pressed_at = sight().under(_pointer);
  if (pressed_at.corner || pressed_at.divider) {
    // It selects its box as a press on it does.
    const std::string &name = _level.box(pressed_at.box).name;
    const bool was = _level.selected(name);
    if (!was)
      select_after(frame.commands(), {name}, focusing);
    _grab = corner_grabbed(_level, pressed_at, _pointer, was);
    return;
  }
  if (const std::size_t at = pressed_at.box; at != no_box) {
    if (presses == 2 && (open(frame, at) || go_through(frame, at)))
      return;
    const Box &pressed = _level.box(at);
    std::vector<std::string> chosen = _level.chosen();
    const bool was = _level.selected(pressed.name);
    if (!was) {
      if (!_shift)
        chosen.clear();
      chosen.push_back(pressed.name);
      select_after(frame.commands(), chosen, focusing);
    }
    _grab = Grab{.box = at,
                 .from = _pointer,
                 .shifted = _shift,
                 .takes_out = _shift && was,
                 .at = _level.placed(at).at};
    // The boxes the selection holds, or the held one will, so a drag in the frame of the
    // press moves them too.
    for (std::size_t box = 0; box < _level.size(); ++box)
      if (was || !focusing
              ? _level.selected(_level.box(box).name)
              : std::ranges::find(chosen, _level.box(box).name) != chosen.end())
        _grab->moving.emplace_back(box, _level.placed(box).at);
    return;
  }
  if (_shift) {
    _select_from = _pointer;
    return;
  }
  if (chosen_here)
    select_after(frame.commands(), {}, focusing);
  _dragging = true;
}

// A right press opens the menu of what lies under the pointer, as menu.ini names a kind
// of thing, with the names its lines take; the ground's, its level's, for none.
void Graph::context(VP::Cook &frame) {
  _hovered = sight().under(_pointer);
  curves_under(_pointer); // where this press is, which may come in the frame of its move
  const std::optional<std::string> line =
      menu_line(frame, _level, sight(), _hovered_curves, _pointer);
  if (!line)
    return;
  frame.commands().send(*line);
  if (_menu_shown.empty())
    _menu_asked = _typed->focus;
}

// A press's select, at once while the graph has the focus; else held for its next cook,
// as the chain's last hands select to the graph in focus, which the focus line the press
// sent makes it only then: so a first press in a graph beside another selects here, and
// never in the graph that had the keys.
void Graph::select_after(VP::CommandPort &commands,
                         std::vector<std::string> nodes,
                         bool focusing) {
  if (focusing)
    _held_select = std::move(nodes);
  else
    send_select(commands, _level, nodes);
}

// What was arranged before the last change, or with again the change taken back last,
// laid out and saved at once, as the change was; or, when a line a person ran came after
// it, undo or redo of that line, run in the terminal through its type as a key's line is,
// or in the current view with no terminal, so a node the graph's Delete key took comes
// back as a box moved does.
void Graph::undo(VP::Cook &frame, bool again) {
  const std::size_t lines = frame.commands().done();
  if (_places.line_last(again, lines)) {
    const std::vector<VP::Usage> usages = frame.commands().usages();
    const bool typed =
        std::ranges::find(usages, "type <value>...", &VP::Usage::usage) != usages.end();
    const std::string_view word = again ? "redo" : "undo";
    const std::string_view now = frame.commands().current();
    frame.commands().send(typed         ? std::format("type {}", word)
                          : now.empty() ? std::string(word)
                                        : std::format("{}: {}", now, word));
    return;
  }
  if (_grab || !_places.take_back(again, lines))
    return;
  _level.lay_anew();
  _eye.stay();
  _places.save(frame);
}

// A switch of what shows, as extras, moves no box: each box shown is placed where it
// shows and saved, as a first drag places them, and the graph stays where a person sees
// it, so the boxes the switch hides come back where they were and those it leaves stay;
// only arrange lays them out anew. Only while the boxes shown are the ones laid out, as
// a level shown anew has none placed yet.
void Graph::keep_places(VP::Cook &frame) {
  if (!_level.laid() || _level.boxes().boxes.empty() ||
      _level.placed().size() != _level.size())
    return;
  _places.hold(_level.boxes(), _level.placed());
  _eye.stay();
  _places.save(frame);
}

// A box dragged is saved at once. A select box selects what it touches. A box pressed
// and let go where it was stays the one selected, or with shift, one selected before the
// press leaves the selection.
void Graph::release(VP::Cook &frame, bool room) {
  _dragging = false;
  _panning = no_box;
  if (const std::optional<glm::vec2> from = std::exchange(_select_from, std::nullopt);
      from && room)
    if (const auto chosen = swept(_level, sight(), select_box(*from)))
      send_select(frame.commands(), _level, *chosen);
  if (!_grab)
    return;
  const Grab grab = *std::exchange(_grab, std::nullopt);
  if (grab.moved) {
    _eye.stay(); // so the boxes a person arranged stay where they see them
    _places.save(frame);
    return;
  }
  if (grab.corner || grab.divider)
    return;
  if (!room || grab.box >= _level.size())
    return;
  const Box &pressed = _level.box(grab.box);
  if (grab.takes_out) {
    std::vector<std::string> chosen = _level.chosen();
    std::erase(chosen, pressed.name);
    send_select(frame.commands(), _level, chosen);
  } else if (!grab.shifted && _level.selection().size() > 1) {
    send_select(frame.commands(), _level, std::span(&pressed.name, 1));
  }
}

// A second press on a row's name that names a file opens it, as a line typed would: a
// node's file, from its folder in the view or the library, the manifest of the recipe a
// node uses, that of a view where it is hosted from, a file's own box, or a row of what
// lies outside naming what a relation reaches, a folder showing in the graph; a box's
// name and its ports open none, nor the rest of a row past its name, which is the box's,
// as a second press there goes into a node. Whether one was opened. open shows the panel
// it hands the file to, as it does for a line typed. On a row of the manifest's it
// opens there, the caret at the line that says it, as jump takes a place.
bool Graph::open(VP::Cook &frame, std::size_t at) {
  const std::size_t row = sight().row_under(at, _pointer);
  const std::filesystem::path opened =
      row == title_row ? _level.box(at).opens
                       : (row < _level.box(at).rows ? _level.rows(at)[row].opens
                                                    : std::filesystem::path());
  if (_level.box(at).lines && row < _level.box(at).rows) {
    const std::size_t line = _level.boxes().manifest.rows[row].line;
    if (line != 0)
      frame.commands().send(std::format(
          "jump {}", VP::quoted(std::format("{}:{}", opened.generic_string(), line))));
    return line != 0;
  }
  if (opened.empty() ||
      (row != title_row && !sight().on_text(at, _level.rows(at)[row].text, _pointer)))
    return false;
  frame.commands().send(std::format("open {}", VP::quoted(opened.generic_string())));
  return true;
}

// The wheel zooms by steps, about the pointer, which stays over the same place of the
// graph, and a middle drag about where it was pressed, a step each PanZoom::drag_step
// pixels it goes sideways, right nearer and left farther; the wheel's turn sideways does
// nothing yet. As near as it goes in here, the graph shows the inside of the box under
// that place, as a second press does; as far out, a level up, once the level it left last
// shows: a turn goes on while the level up is read, which would take it up a level each
// step. Where the wheel and a drag on the ground took the graph is not kept, so a view
// shows from home again.
void Graph::turn(VP::Cook &frame, float steps, glm::vec2 about) {
  const Eye::Reached reached = _eye.turn(steps, about - glm::vec2(_area->offset));
  if (reached == Eye::Reached::out && _eye.aim().kind != Aim::Kind::left)
    going().leave(frame);
  if (reached != Eye::Reached::in)
    return;
  if (const std::size_t at = sight().hit(about); at != no_box && _level.box(at).role)
    going().enter(frame, at);
}

// The boxes shown leave the .ini, where they were put and the sizes they were given, so
// the graph lays them out alone again and shows them from home; the boxes of the other
// levels the .ini keeps stay. Saved at once, and taken back by control with z, as a drag.
void Graph::arrange_anew(VP::FilePort &files) {
  _places.remember(_lines);
  _places.forget(_level.boxes());
  _level.lay_anew();
  _eye.go_home();
  _places.keep(files);
}

const std::string &Graph::ini() const {
  return _places.ini();
}

bool Graph::saved() {
  return _places.saved();
}

// What another graph saved of the file this one shows, laid out anew.
void Graph::take(std::string_view text) {
  if (_places.take(text))
    _level.lay_anew();
}

// A save by any graph of the chain reaches the others showing that file, read once as it
// was saved, a frame later at most, and read only when another graph shows it. A file the
// disk will not give back by then is named in the log, and the others keep what they
// show, which their next save writes.
void Graph::share(VP::Cook &frame) {
  for (VP_VIEW::Graph *const graph : *_graphs) {
    if (!graph->saved() || graph->ini().empty())
      continue;
    std::string text;
    try {
      for (VP_VIEW::Graph *const other : *_graphs)
        if (other != graph && other->ini() == graph->ini()) {
          if (text.empty())
            text = frame.files().read(graph->ini());
          other->take(text);
        }
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::error, failure.what());
    }
  }
}

// A move of the frame before in the folder of the view shown carries what the boxes show,
// as Places::follow carries where they are, and the node interact names; the lines keep
// that.
void Graph::follow_panes(VP::Cook &frame) {
  const VP::View *const view = frame.view(_level.shown());
  if (frame.files().moved().empty() || !view || view->file.empty())
    return;
  const Carried carried(
      frame.files().moved(),
      std::filesystem::absolute(view->file.parent_path()).lexically_normal());
  if (const std::string interact =
          _interact.empty() ? _interact : carried.node(_interact);
      interact != _interact) {
    frame.commands().send(
        interact.empty()
            ? std::format("{}: param unset {} {}", _view, _name, interact_param)
            : std::format(
                  "{}: param set {} {} {}", _view, _name, interact_param, interact));
    _interact = interact;
  }
  if (std::optional<Previews> previews = _panes.follow(carried)) {
    send_previews(frame.commands(), own(), *previews);
    _panes.take(*std::move(previews));
    _level.lay_anew();
  }
}

// The manifest of the view or the folder shown, read as its box is built, and again once
// it changed on disk, as a param set on it does; none for a folder holding none. One that
// cannot be read lists no line, its cause logged once (RC04).
void Graph::follow_manifest(VP::Cook &frame, const std::filesystem::path &file) {
  if (file.empty()) {
    _manifest.reset();
    _manifest_path.clear();
  } else if (file != _manifest_path) {
    _manifest_path = file;
    _manifest.reset();
    try {
      _manifest = frame.file(
          std::filesystem::absolute(_manifest_path).lexically_normal().string());
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::error, failure.what());
    }
  }
  _now.manifest = _manifest ? frame.files().version(*_manifest) : 0;
}

// The wheel with control over the manifest's box scrolls its lines, down, or across as it
// turns sideways or with shift held, as the editor's, a turn up showing those above.
void Graph::scroll(std::size_t at, glm::vec2 turn) {
  const Placed &placed = _level.placed(at);
  const glm::vec2 most(static_cast<float>(placed.across_most),
                       static_cast<float>(placed.past + placed.more));
  const glm::vec2 by = (_shift ? glm::vec2(turn.y, 0.0f) : turn) * scrolled_lines;
  _scrolled = glm::clamp(glm::min(_scrolled, most) - by, glm::vec2(0.0f), most);
  _level.lay_anew();
}

// Whether a point is on the image of the box whose node interact names, while it shows
// one, where the graph leaves the pointer to its project; never with control, which pans
// and zooms the image.
bool Graph::on_interacting(glm::vec2 point) const {
  if (_interact.empty() || _control)
    return false;
  const std::size_t at = sight().image_under(point);
  return at != no_box && _level.box(at).name == _interact;
}

// While a box's image takes the pointer, over it or in a drag begun on it, its project
// reads the pointer as over its own window where the whole image would show, as the
// output panel's interact hands its picture's: so its camera turns as a ball under a
// drag, and comes nearer under the wheel. Only while the graph has the focus, so its
// first press only gives it that, and a menu open over the image keeps its own.
void Graph::hand(VP::Cook &frame) {
  if (_typed->focus != _name)
    return;
  const std::size_t at = _handing                   ? _level.find(_interact)
                         : on_interacting(_pointer) ? sight().image_under(_pointer)
                                                    : no_box;
  if (at >= _level.size() || !_panes.image_in(_level.box(at)))
    return;
  // The whole image, as Previews.vert fills the box with it at its aspect, then nears
  // and moves it as its look says, for an image of the window's size; a lone stage drawn
  // alone draws at the box's aspect, so it fills the box.
  const VP_VIEW::Rect room = sight().pane(at);
  const glm::vec2 whole = glm::max(glm::vec2(room.extent), glm::vec2(1.0f));
  const glm::vec2 pixels = glm::max(glm::vec2(frame.resolution()), glm::vec2(1.0f));
  const glm::vec2 fill =
      _panes.drawn_alone(*_panes.image_in(_level.box(at)))
          ? glm::vec2(1.0f)
          : whole * std::min(pixels.x / whole.x, pixels.y / whole.y) / pixels;
  const Look seen = _panes.seen(*_panes.image_in(_level.box(at)));
  const glm::vec2 size = whole * seen.zoom / fill;
  const glm::vec2 offset = glm::vec2(room.offset) -
                           ((1.0f - fill) * 0.5f / fill + seen.from) * whole * seen.zoom;
  frame.hand_pointer(_level.shown(), offset, size);
}

// The image of the box a drag with control holds goes as far as the pointer went, as a
// fraction of the box, as the output panel's image does (RV09); the box gone, the drag
// ends.
void Graph::pan_image(glm::vec2 to) {
  const std::string *const image =
      _panning < _level.size() ? _panes.image_in(_level.box(_panning)) : nullptr;
  if (!image) {
    _panning = no_box;
    return;
  }
  const VP_VIEW::Rect shows = sight().pane(_panning);
  _panes.look(*image).drag((to - _pointer) /
                           glm::max(glm::vec2(shows.extent), glm::vec2(1.0f)));
}

// From where the shift press began to the pointer, either way, cut at the area.
VP_VIEW::Rect Graph::select_box(glm::vec2 from) const {
  const glm::ivec2 low(glm::round(glm::min(from, _pointer)));
  const glm::ivec2 high(glm::round(glm::max(from, _pointer)));
  return cut({.offset = low, .extent = glm::uvec2(high - low)}, *_area);
}

// While no box lies under the pointer and no drag goes on.
void Graph::curves_under(glm::vec2 point) {
  _hovered_curves.clear();
  if (_hovered.box != no_box || _grab || _dragging || _select_from ||
      !inside(*_area, point))
    return;
  curves_near(_level.layout().routes(),
              _level.layout().waypoints(),
              _manhattan,
              _eye.look(),
              glm::vec2(_area->offset),
              point,
              _hovered_curves);
  std::erase_if(_hovered_curves,
                [&](const auto &near) { return !_level.shows(near.second, _layers); });
}

void Graph::pin(VP::Call &call) {
  pin_image(call, own());
}

void Graph::preview(VP::Call &call) {
  preview_image(call, own());
}

// The graph goes, whoever sent the line, as a cd a person types in a terminal moves that
// terminal alone and never comes here, but one typed in the terminal linked with this
// graph, by its whole path: the graph's panel then stays where it is, hidden too, as the
// person looks at the terminal.
void Graph::cd(VP::Call &call) {
  const auto sent = [](const VP::Event &event) {
    return event.kind == VP::Event::Kind::key && event.down && event.name == "enter";
  };
  Going ways = for_line(going(), call);
  const std::string &focus = _typed->focus;
  ways.shows = !_tab.linked_in(focus) || std::ranges::none_of(_typed->to(focus), sent);
  ways.cd(call, _tab.place());
  if (ways.went.empty())
    return;
  // As Tab::follow says it: none at the top of the start view.
  const VP::View *const shown = call.view(_level.shown());
  _tab.went(_level.shown().empty() && shown &&
                    same_place(shown->file.parent_path(), ways.went)
                ? std::string()
                : ways.went.string(),
            ways.into);
}

void Graph::show_path(VP::Call &call) {
  for_line(going(), call).show_path(call);
}

// A second press on a box goes into its inside, and on the name of what lies outside,
// which has no role, up a level. Whether it went.
bool Graph::go_through(VP::Cook &frame, std::size_t at) {
  if (_level.box(at).role)
    return going().enter(frame, at);
  if (sight().row_under(at, _pointer) != title_row)
    return false;
  going().out(frame);
  return true;
}

Going Graph::going() {
  return {_view, _name, _kind, *_relations, _level, _inside, _eye};
}

Ground Graph::ground() {
  return {_level, _places, _eye, _lines};
}

Own Graph::own() {
  return {_view, _name, _project, _pins, _interact, _level, _panes};
}

Sight Graph::sight() const {
  return {*_area, _eye, _level, _panes};
}

VP_OPERATOR(Graph);
