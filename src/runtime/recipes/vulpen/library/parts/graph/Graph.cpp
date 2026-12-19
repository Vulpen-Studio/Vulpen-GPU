// The graph part's operator. It runs past 800 lines (CPP12), as a class in the unnamed
// namespace, so that two copies of the part never clash, keeps its methods to one file;
// what needs none of its state lives in the headers beside it.
#include "Graph.h"

#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Presented.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <format>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>

namespace {

// "I am the true vine, and my Father is the husbandman." John 15:1

// A box is its border, then its fill, then its name's band, and one holding boxes is that
// over its rows, then its sides and its bottom round the boxes inside it, which show
// through; then a mark a port, where its curves land: a square where it writes, an
// arrowhead of arrow_steps rects into the box where it reads, so a curve shows which way
// it carries.
constexpr std::uint32_t box_rects = 6;
constexpr std::uint32_t arrow_steps = 3;
constexpr std::uint32_t mark_room = 12;   // rects of marks a box, on average
constexpr std::uint32_t select_rects = 4; // the select box's edges
constexpr std::uint32_t corner_rects = 8; // two a corner of the box the pointer is over
// The interact toggle of a box showing an image: its edge, its fill, and while on the
// square lit inside it.
constexpr std::uint32_t toggle_rects = 3;
// The divider over a box's preview.
constexpr std::uint32_t divider_rects = 1;
constexpr std::uint32_t rect_room =
    (box_rects + mark_room + toggle_rects + divider_rects) * node_room + select_rects +
    corner_rects;
// The area, whose lines its shaders draw.
constexpr std::uint32_t ground_room = 1;
// The names, rows and ports of the boxes, then the rows of the files they show in what is
// left, a Label a run of one role, so however many rows show, the names show.
constexpr std::uint32_t label_room = 4096;
constexpr std::uint32_t character_room = 32768; // their characters
// A curve a line and a corner of each reader's way, as many as its levels have.
constexpr std::uint32_t curve_room = 8192;
constexpr std::int32_t border_width = 1; // in pixels
// The band behind a box's name: the fill blended this far toward what the box is, as its
// name's color says, so the name reads as a tab apart from the rows it lists.
constexpr float title_tone = 0.25f;
// How far from the divider over a box's preview, in pixels on screen, a press takes it.
constexpr float divider_reach = 3.0f;
// The interact toggle's side, of the band of a box's name, and the fewest pixels it
// shows at: smaller, the box is too far out to press it.
constexpr float toggle_size = 0.6f;
constexpr float toggle_least = 4.0f;
// The square lit inside a toggle that is on, as a share of the gap from its edge to its
// middle, so it still reads as a button to press off.
constexpr float toggle_lit_inset = 0.5f;
constexpr std::int32_t selected_width = 2; // a selected box's border, in pixels
constexpr float mark_size = 6.0f;          // a port's mark, in pixels at zoom 1
// A cubic's handles, of its radius, that keep it on a quarter circle.
constexpr float quarter = 0.5523f;
constexpr float drag_least = 3.0f; // pixels a press moves before a box follows
// A corner a drag pulls: how far in from it a press takes it, never past a quarter of the
// box, so a small box still moves, and how far out, past the box's edges, so a press
// near the corner needs no aim; and its mark's arms, in pixels.
constexpr float corner_reach = 12.0f;
constexpr float corner_out = 6.0f;
constexpr float corner_arm = 12.0f;
constexpr float corner_width = 2.0f;
constexpr float corner_share = 0.25f; // of the box's shorter side, the most either takes
// Zoomed in this near, the graph shows the inside of the box under the pointer, however
// many boxes home made room for, so a box is gone into as close at
// every level; zoomed out to this share of as near as home is, as far as the wheel goes
// here, a level up: a quarter, then 1.3 times as far again, so a few turns past where
// the boxes grow small do not leave by chance.
constexpr float enter_zoom = 3.0f;
constexpr float leave_share = 0.25f / 1.3f;
// The steps of the wheel a level gone up to stops short of going in again, so a little
// more zoom goes back where the zooming out began.
constexpr int focus_steps = 2;
constexpr std::string_view enter_key = "."; // into the box selected, or under the pointer
constexpr std::string_view leave_key = ","; // up a level
constexpr std::string_view every_key = "a"; // with control, every box selected
constexpr std::string_view undo_key = "z";  // with control the last change of where the
                                            // boxes are taken back, with shift too again
// Its kind while its kind param names none, its recipe's name. The kind is its tab's
// first word, which a press on goes to the top view's folder.
constexpr std::string_view own_kind = "graph";
// The ports a graph node chains by, the graphs before it and those it hands on.
constexpr std::string_view before_port = "before";
constexpr std::string_view graphs_port = "graphs";
constexpr std::string_view place_port = "place"; // to the terminals it pairs with
constexpr std::string_view terminal_recipe = "command-line";
// The images the boxes show behind their rows, by node.port, which graph preview sets.
constexpr std::string_view previews_param = "previews";
// The node whose box's image takes the pointer's presses and the wheel, as the output
// panel's interact gives its picture them; its toggle sets it.
constexpr std::string_view interact_param = "interact";
// The node of its own view that lends a lone .vert or .frag the stage it lacks, so its
// box draws it alone, as the stand-ins part does.
constexpr std::string_view stand_ins_param = "stand_ins";

// The node a previews entry is of: an image's, before its port; a file's, by its folder.
std::string entry_node(std::string_view entry) {
  return entry.find('/') == std::string_view::npos
             ? std::string(VP::port_node(entry))
             : node_of_file(file_entry(entry).first);
}

// The files of a view that are their node's one draw stage, a .vert or a .frag alone, as
// the engine reads a folder holding no other draw stage, by their path from the view's
// folder, as a previews entry names a file.
std::vector<std::string> lone_stages(const VP::View &flat) {
  std::vector<std::string> lone;
  for (const VP::Node &node : flat.nodes)
    for (const std::string_view stage : {VP::vertex_stage, VP::fragment_stage}) {
      if (!std::ranges::all_of(VP::stages, [&](std::string_view each) {
            return each == VP::compute_stage ||
                   VP::holds_stage(node, each) == (each == stage);
          }))
        continue;
      const auto file = std::ranges::find_if(
          node.files, [&](const std::string &each) { return each.ends_with(stage); });
      lone.push_back(entry_path(VP::folder_in(flat, node.name) / *file));
    }
  return lone;
}

// Why a lone stage draws nothing alone, as rows of at most columns characters, broken
// between words, in the error role, which its box shows in the image's place (A02).
std::vector<CodeRow> refusal_rows(std::string_view text, std::size_t columns) {
  std::vector<CodeRow> rows;
  std::string row;
  const auto end_row = [&] {
    rows.push_back(
        {.text = std::exchange(row, {}), .runs = {{0, VP_VIEW::role("error")}}});
  };
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t space = std::min(text.find(' ', at), text.size());
    const std::string_view word = text.substr(at, space - at);
    if (!row.empty() && row.size() + 1 + word.size() > columns)
      end_row();
    if (!row.empty())
      row += ' ';
    row += word;
    at = space + 1;
  }
  if (!row.empty())
    end_row();
  return rows;
}

// What of a Rect lies inside another, in its colors; no extent when nothing does.
VP_VIEW::Rect cut(const VP_VIEW::Rect &rect, const VP_VIEW::Rect &by) {
  const glm::ivec2 to = rect.offset + glm::ivec2(rect.extent);
  const glm::ivec2 by_to = by.offset + glm::ivec2(by.extent);
  const glm::ivec2 from{std::max(rect.offset.x, by.offset.x),
                        std::max(rect.offset.y, by.offset.y)};
  const glm::ivec2 end{std::min(to.x, by_to.x), std::min(to.y, by_to.y)};
  VP_VIEW::Rect shown = rect;
  shown.offset = from;
  shown.extent =
      end.x <= from.x || end.y <= from.y ? glm::uvec2(0) : glm::uvec2(end - from);
  return shown;
}

// Whether two Rects share a pixel.
bool touches(const VP_VIEW::Rect &rect, const VP_VIEW::Rect &by) {
  return cut(rect, by).extent.x != 0;
}

bool inside(const VP_VIEW::Rect &area, glm::vec2 point) {
  return VP_VIEW::contains(area, point);
}

// Whether a text holds the words, whatever their case, as the graph's find takes them.
bool mentions(std::string_view text, std::string_view words) {
  const auto same = [](char a, char b) {
    return std::tolower(static_cast<unsigned char>(a)) ==
           std::tolower(static_cast<unsigned char>(b));
  };
  return !std::ranges::search(text, words, same).empty();
}

// Whether a line can name a box, as select takes its words: what lies outside, named with
// a blank, it cannot, nor a file or a folder whose name holds one.
bool nameable(std::string_view name) {
  return name.find_first_of(" \t\r") == std::string_view::npos;
}

// Whether a menu kind is a level's ground, which the graph's ground() names, as no box
// is.
bool background(std::string_view kind) {
  return kind == "ground" || kind == "inside" || kind == "level";
}

// The kinds of a menu.ini section a node is, which several boxes selected share: one a
// person made, and one a drop copied.
bool node_kind(std::string_view kind) {
  return kind == "node" || kind == "dropped";
}

// The kind of what several boxes selected are, whose lines join them or run once for
// each: two nodes a pair, more nodes several, and folders; one box keeps its own.
std::string_view kind_of_several(std::string_view kind, std::size_t count) {
  if (count == 2 && node_kind(kind))
    return "pair";
  if (count > 2 && node_kind(kind))
    return "nodes";
  if (count > 1 && kind == "folder")
    return "folders";
  return kind;
}

// The view hosting the one named, found from the start view down the views
// each hosts, by the names lines address them with; none for that one, or one no view
// hosts.
template <class Port>
std::optional<std::string> host_of(Port &port, std::string_view name) {
  std::vector<std::string> hosts{std::string()};
  for (std::size_t at = 0; at < hosts.size() && !name.empty(); ++at)
    if (const VP::View *const host = port.view(hosts[at]))
      for (const VP::Child &child : host->children) {
        if (child.name == name)
          return hosts[at];
        hosts.push_back(child.name);
      }
  return std::nullopt;
}

// A path as a line sent takes it, from where vulpen started, as the prompt names its
// folder, and ./ before one at the top, which open would take for a file the view holds
// by name; the menus name it from where the prompt is, in the lines they hand the
// terminal, and so does a tab's word, given the place.
std::string
typed_path(const std::filesystem::path &path,
           const std::filesystem::path &from = std::filesystem::current_path()) {
  const std::filesystem::path typed = path.lexically_proximate(from);
  return (typed.has_parent_path() ? typed : "." / typed).generic_string();
}

// A path as cd answers it, from where vulpen started, as a prompt names a folder.
std::string said_path(const std::filesystem::path &path) {
  return path.lexically_proximate(std::filesystem::current_path()).generic_string();
}

// A folder cd goes to, whole and normal, by its path, refused where none is there, naming
// why, so a line refused moves nothing; one for the graph and a terminal alike. A root,
// as / or C:\, which no folder lists, is one while it lists anything.
void must_be_folder(VP::FilePort &files, const std::filesystem::path &path) {
  const bool root = path == path.parent_path();
  const std::vector<std::string> names = files.list(path.parent_path().string());
  if (root ? names.empty()
           : std::ranges::find(names, path.filename().string() + '/') == names.end())
    throw std::runtime_error(std::format("{} is no folder", said_path(path)));
}

// Whether two paths name one place, each from where vulpen started or whole, as a line
// gives a path either way.
bool same_place(const std::filesystem::path &one, const std::filesystem::path &other) {
  return std::filesystem::absolute(one).lexically_normal() ==
         std::filesystem::absolute(other).lexically_normal();
}

// The folders of a view's level no node names: at its top, but the folders of what its
// nodes share, the hidden ones and its hosted views', or in a node's inside; each shows
// as a box, which a right press makes a node, as every folder in a view is a node's
// (RV08). At its top too the files beside its manifest while no node holds them, each a
// box a press opens, as the manifest's, until the top folder is a node, node root, whose
// box lists them; in a node's inside every file is the node's, and the top's inside holds
// no folder, as the nodes in it show beside it. A folder's name ends with /, as the file
// port lists it. Read as the level is built, as a node remove keep, which leaves the
// folder, builds it anew.
std::vector<std::string>
strays_of(VP::FilePort &files, const VP::View &edited, std::string_view inside) {
  const std::filesystem::path folder = edited.file.parent_path() / VP::path_of(inside);
  std::vector<std::string> strays;
  if (!inside.empty() && VP::is_top(edited, inside))
    return strays;
  const bool top_node = std::ranges::find(edited.nodes, VP::top_node, &VP::Node::name) !=
                        edited.nodes.end();
  std::vector<std::string> names;
  try {
    names = files.list(folder.lexically_normal().string());
  } catch (const std::runtime_error &) {
    return strays; // a folder it cannot list holds none it shows
  }
  for (const std::string &name : names) {
    if (name.starts_with('.'))
      continue;
    if (!name.ends_with('/')) {
      if (inside.empty() && !top_node && name != VP::manifest_file &&
          !name.ends_with('~'))
        strays.push_back(name);
      continue;
    }
    const std::string bare = name.substr(0, name.size() - 1);
    const std::string node = inside.empty() ? bare : std::format("{}.{}", inside, bare);
    // A folder named like the top node is no node's (the load says so), so it shows.
    if ((inside.empty() && (bare == VP::contracts_folder || bare == VP::shared_folder ||
                            std::ranges::find(edited.children, bare, &VP::Child::name) !=
                                edited.children.end())) ||
        (std::ranges::find(edited.nodes, node, &VP::Node::name) != edited.nodes.end() &&
         !(inside.empty() && VP::is_top(edited, node))))
      continue;
    strays.push_back(name);
  }
  return strays;
}

// Whether a path names a folder, as its folder lists it with a / after its name, as the
// editor part tells one, which open hands the graph rather than the editor.
bool folder_named(VP::FilePort &files, const std::filesystem::path &path) {
  const std::vector<std::string> names = files.list(path.parent_path().string());
  return path.filename().empty() ||
         std::ranges::find(names, path.filename().string() + '/') != names.end();
}

// The view vulpen hosts whose folder this is, by the name lines address it with, empty
// for the start view; none for a folder no view is.
template <class Port>
std::optional<std::string> view_in(Port &port, const std::filesystem::path &folder) {
  std::vector<std::string> views{std::string()};
  for (std::size_t at = 0; at < views.size(); ++at)
    if (const VP::View *const view = port.view(views[at])) {
      if (view->file.parent_path().lexically_normal() == folder.lexically_normal())
        return views[at];
      for (const VP::Child &child : view->children)
        views.push_back(child.name);
    }
  return std::nullopt;
}

// The panel holding a graph, shown as a line taking the graph somewhere asks, hidden or a
// tab behind another, while a docking part arranges the view's panels; sent before the
// graph moves, so a line the docking part refuses moves nothing.
void show_panel(VP::CommandPort &commands, std::string_view view, std::string_view node) {
  const std::vector<VP::Usage> usages = commands.usages();
  if (std::ranges::find(usages, "panel show <node>", &VP::Usage::usage) != usages.end())
    commands.send(std::format("{}: panel show {}", view, node));
}

// The line of the ground nearest a place of the graph, along an axis.
std::int32_t line_near(float at) {
  return static_cast<std::int32_t>(std::lround(at / line_spacing)) * line_spacing;
}

// The line of the ground past a place of the graph along an axis, the way given.
std::int32_t line_past(std::int32_t at, int way) {
  const float lines = static_cast<float>(at) / static_cast<float>(line_spacing);
  return static_cast<std::int32_t>(way > 0 ? std::floor(lines) + 1.0f
                                           : std::ceil(lines) - 1.0f) *
         line_spacing;
}

// The way an arrow key points along each axis; none for any other key.
glm::ivec2 arrow_of(std::string_view key) {
  return {key == "right"  ? 1
          : key == "left" ? -1
                          : 0,
          key == "down" ? 1
          : key == "up" ? -1
                        : 0};
}

// The Rect from one corner to the other, rounded to whole pixels.
VP_VIEW::Rect between(glm::vec2 from, glm::vec2 to, std::uint32_t role) {
  const glm::ivec2 low(glm::round(from));
  const glm::ivec2 high(glm::round(to));
  return {.offset = low,
          .extent = glm::uvec2(glm::max(high - low, glm::ivec2(0))),
          .role = role};
}

// How far a corner reaches into a box, as its press or its mark's arms: as far as given,
// never past the corner's share of the box's shorter side.
float corner_in(const VP_VIEW::Rect &box, float most) {
  return std::min(
      most, static_cast<float>(std::min(box.extent.x, box.extent.y)) * corner_share);
}

// What control does over a box's image while it is held there, so a press or a turn that
// moves nothing says why: whole, the image fills its box and no edge shows, so only
// the wheel up brings it nearer, and a drag moves it once it is.
std::string told_look(const std::string &image, float zoom) {
  if (zoom <= 1.0f)
    return std::format("the wheel up brings {} nearer; a drag then moves it", image);
  return std::format(
      "{} {:.1f} times nearer: a drag moves it; the wheel down takes it back",
      image,
      zoom);
}

} // namespace

void Graph::bind(VP::Bind &node) {
  _area = &node.input<VP_VIEW::Rect>("area");
  _font = &node.input<VP_VIEW::Metrics>("font");
  _typed = &node.input<VP_VIEW::Typed>("typed");
  _name = node.name();
  _view = node.view_name();
  _inside = node.sets("inside") ? node.param<std::string>("inside") : std::string();
  _project = node.sets(project_param)
                 ? std::optional(node.param<std::string>(project_param))
                 : std::nullopt;
  _kind =
      node.sets(kind_param) ? node.param<std::string>(kind_param) : std::string(own_kind);
  // The pins part of its desk's output panel, which graph pin adds an image to; none in
  // a graph of no desk.
  _pins = node.sets("pins") ? node.param<std::string>("pins") : std::string();
  set_previewed(node.sets(previews_param)
                    ? split_names(node.param<std::string>(previews_param))
                    : std::vector<std::string>());
  _interact =
      node.sets(interact_param) ? node.param<std::string>(interact_param) : std::string();
  std::string stand_ins = node.sets(stand_ins_param)
                              ? node.param<std::string>(stand_ins_param)
                              : std::string();
  if (stand_ins != _stand_ins)
    _laid = false; // a lone stage given no range draws alone, or shows its rows
  _stand_ins = std::move(stand_ins);
  _relations = &node.input<VP_VIEW::Relations>("relations");
  _git = connected(node.view(), _name, "git") ? &node.input<VP_VIEW::GitStatus>("git")
                                              : nullptr;
  _layers = node.sets("relations") ? layers_of(node.param<std::string>("relations"))
                                   : every_layer;
  _buttons = &node.output<VP_VIEW::Items>("layers");
  _tip = &node.output<VP_VIEW::Items>("tip");
  _tip_place = &node.output<VP_VIEW::Rect>("tip-place");
  buttons(*_buttons, _layers, _view, _name);
  _heating.heat = node.sets("heat") ? heat_of(node.param<std::string>("heat")) : Heat{};
  heat_buttons(*_buttons, _heating.heat, _view, _name);
  _heating.stale();
  _manhattan =
      !node.sets("manhattan") || manhattan_of(node.param<std::string>("manhattan"));
  _extras = !node.sets("extras") || extras_of(node.param<std::string>("extras"));
  look_buttons(*_buttons, _manhattan, _extras, _view, _name);
  _place = &node.output<VP_VIEW::Place>(place_port);
  _place->graph = _name;
  _here = &node.output<VP_VIEW::Place>("here");
  chain(node);
  _rects = node.upload<VP_VIEW::Rect>("rects", rect_room);
  _labels = node.upload<VP_VIEW::Label>("labels", label_room);
  _characters = node.upload<VP_VIEW::Character>("characters", character_room);
  _curves = node.upload<VP_VIEW::Curve>("curves", curve_room);
  _previews = node.upload<VP_VIEW::Preview>("previews", node_room);
  _tabs = &node.output<VP_VIEW::Items>("tabs");
  _ground = node.upload<VP_VIEW::Rect>("ground", ground_room);
  _pan = node.value<glm::vec2>("pan");
  _zoom = node.value<float>("zoom");
  _spacing = node.value<float>("spacing");
}

// The graphs before it come through a connection to its before, when one brings them, and
// it hands them on with itself; the last of the chain, whose graphs no graph node's
// before takes, registers the graph's commands for them all.
void Graph::chain(VP::Bind &node) {
  const std::span<const VP::Connection> connections = node.view().connections;
  _head = std::ranges::none_of(connections, [&](const VP::Connection &c) {
    return c.from.node == _name && c.from.port == graphs_port &&
           std::ranges::any_of(
               c.to, [](const VP::Endpoint &to) { return to.port == before_port; });
  });
  // Its place reaches the menus too, which a press in any graph opens.
  _prompts.clear();
  const std::span<const VP::Node> nodes = node.view().nodes;
  for (const VP::Connection &connection : connections)
    if (connection.from.node == _name && connection.from.port == place_port)
      for (const VP::Endpoint &to : connection.to)
        if (const auto found = std::ranges::find(nodes, to.node, &VP::Node::name);
            found != nodes.end() && found->recipe == terminal_recipe)
          _prompts.push_back(to.node);
  // A press on its tab's words runs them in its terminal, which counts their paths from
  // its own folder, so they are named again as cd there moves it.
  if (const std::string_view own =
          _prompts.empty() ? std::string_view()
                           : held_param(node.view(), _prompts.front(), prompt_param);
      own != _prompt_own) {
    _prompt_own = own;
    _tab_named = false;
  }
  _before = connected(node.view(), _name, before_port)
                ? &node.input<VP_VIEW::Graphs>(before_port)
                : nullptr;
  _graphs = &node.output<VP_VIEW::Graphs>(graphs_port);
  *_graphs = _before ? *_before : VP_VIEW::Graphs{};
  _graphs->push_back(this);
  if (!_head)
    return;
  _select = node.command("select [<node>...]",
                         "selects nodes of the view the graph shows, views it hosts, or "
                         "files and folders it shows, in place of those selected; with "
                         "none, none");
  _selected = node.command(
      "selected",
      "lists the nodes, views, files and folders the graph has selected, as a line names "
      "each: a node or a view by its name, a file or a folder by its path");
  _find = node.command("select find <value>...",
                       "selects the next box the graph shows, after the one selected "
                       "last, whose name or a row holds the words, joined by single "
                       "blanks, whatever their case, as its find bar finds them; the "
                       "graph stays where it is");
  _cd = node.command("cd [<folder>]",
                     "goes into a box the graph shows, a node's, a view's or a "
                     "folder's, as a second press on it does, or into a folder by its "
                     "path, showing the graph's panel; .. goes up a level, as , does, "
                     "and / to the top; with none, says where the graph is, / at the "
                     "top of the view vulpen started with; typed in a terminal's field "
                     "and sent, moves that terminal's own folder alone, which its "
                     "prompt shows and its lines count from, / back to the view's, and "
                     "with none says where the terminal is");
  _show = node.command("graph show <path>",
                       "goes to the folder holding a file or a folder, by its path, as "
                       "cd goes to a folder, and selects the box showing it there, in "
                       "focus, showing the graph's panel");
  _pin =
      node.command("graph pin <port>",
                   "keeps the image a node of the view shown makes, by node.port, in "
                   "view in the output panel of the desk shown, under a tab of its own "
                   "named for the node, live while the person works elsewhere, "
                   "showing the panel; its close mark lets it go");
  _preview = node.command("graph preview <port> [<value>]",
                          "shows the image a node of the view shown makes, by node.port, "
                          "behind the rows of the box showing the node, its own or the "
                          "box of the node holding it, in place of what that box showed; "
                          "or a file of a node, by its path, as tone/Tone.comp, or "
                          "./Glow.frag beside the manifest, its rows a value names, as "
                          "3-8, else from its first, in the editor's colors; given the "
                          "one shown and no rows, hides it again");
  _arrange = node.command("arrange",
                          "lays out the boxes the graph shows as it does alone, letting "
                          "go of where they were put and the sizes they were given "
                          "there; control with z in the graph takes it back");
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
        _here->folder != at.folder || _here->graph != at.graph)
      *_here = at;
  }
  _lines = frame.commands().done();
  // As its project param says, so a desk's graph keeps its place while another's view is
  // current.
  const std::string shown(
      desk_view([&](std::string_view name) { return frame.view(name); },
                _project,
                frame.commands().current(),
                _shown));
  const bool folder = !_relations->folder.empty();
  if (_tabs->empty() || shown != _shown) {
    // While the param names a folder, which the folder read lags as a reading comes after
    // the line unsetting it.
    if (!_tabs->empty() && !_relations->asked.empty())
      show_view(frame.commands());
    show(shown);
  }
  if (const VP::View *const view = frame.view(shown); folder || view)
    arrange(frame,
            folder ? std::filesystem::path(_relations->top) : view->file.parent_path());
  else
    arrange(frame, {});
  follow(frame.files());
  follow_previews(frame);
  if (_held_select)
    select(frame.commands(), *std::exchange(_held_select, std::nullopt));
  for (const VP::Event &event : _typed->to(_name))
    if (event.kind == VP::Event::Kind::key && event.name == "control")
      _control = event.down;
    else if (event.kind == VP::Event::Kind::key && event.name == "shift")
      _shift = event.down; // as the window says too, in this order for a key with it
    else if (event.kind == VP::Event::Kind::key && event.down)
      key(frame, event.name);
  const VP::View *const edited = folder ? &_relations->tree : frame.view(shown);
  const VP::View *const flat = folder ? &_relations->tree : frame.unfolded(shown);
  _hosted.clear();
  for (std::size_t child = 0; edited && !folder && child < edited->children.size();
       ++child)
    _hosted.push_back(frame.view(edited->children[child].name));
  const std::span<const VP::NodePort> ports =
      folder ? std::span<const VP::NodePort>() : frame.ports(shown);
  if (_extras != _built_extras)
    keep_places(frame);
  if (edited != _built_edited || flat != _built_flat || _inside != _built_inside ||
      _relations->folder != _built_folder || _relations->changes != _built_changes ||
      (_git && _git->changes != _built_git) || _hosted != _built_hosted ||
      ports.data() != _built_ports.data() || ports.size() != _built_ports.size() ||
      _extras != _built_extras)
    build(frame.files(), edited, flat, ports);
  else if (_relations->asked != _placed)
    place(edited, flat);
  if (!std::exchange(_tab_named, true))
    name_tab(frame);
  const glm::uvec2 cell = _font->font.base;
  const bool room = edited && flat && _area->extent.x != 0 && _area->extent.y != 0 &&
                    cell.x != 0 && cell.y != 0 && _font->font.cell.x != 0;
  if (room)
    follow_font();
  // What the boxes show under their rows, before they are laid out for it, room or not,
  // so the layout and the commands read this frame's images and rows (C02).
  follow_made(frame);
  follow_code(frame);
  const auto lay_out = [&] {
    if (room && (!_laid || cell != _laid_cell)) {
      lay_shows();
      _layout.lay_out(_boxes, _arranged, _shows, cell);
      _laid = true;
      _laid_cell = cell;
    }
  };
  lay_out();
  if (!_at_home && !_homing)
    _showing.clear(); // a person moved the graph, which stays where they moved it
  // Home again as the area changes size while at home, as the window is maximized.
  if (room && (std::exchange(_homing, false) || (_at_home && _area->extent != _homed))) {
    home();
    _home_zoom = _pan_zoom.zoom;
    _at_home = _left.empty();
    if (!_left.empty())
      focus(std::exchange(_left, {}));
    else if (!_showing.empty())
      show_asked(frame);
  }
  follow_menu();
  // A press may send a line that edits the view shown, as open does the ide's own, or
  // closes it; the boxes, built from the view before, stay until the next frame.
  for (const VP::Event &event : frame.input().events())
    follow(frame, room, event);
  lay_out(); // as a drag placed a box
  frame.set(_pan, _pan_zoom.pan);
  frame.set(_zoom, _pan_zoom.zoom);
  frame.set(_spacing, static_cast<float>(line_spacing));
  if (room) {
    _hovered = under(_pointer);
    _hovered_more = more_under();
    hand(frame);
    curves_under(_pointer);
    _heating.weigh(frame,
                   _boxes,
                   _shown,
                   folder ? std::string_view(_relations->top) : std::string_view());
    write(frame, cell);
    write_tip();
    return;
  }
  // No room, no work: nothing written draws nothing.
  _tip->clear();
  frame.write(_ground, 0);
  frame.write(_rects, 0);
  frame.write(_labels, 0);
  frame.write(_characters, 0);
  frame.write(_curves, 0);
  frame.write(_previews, 0);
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
  if (call.is(_arrange))
    here.arrange(call);
  else if (call.is(_find))
    here.find(call);
  else if (call.is(_cd))
    here.cd(call);
  else if (call.is(_show))
    here.show_path(call);
  else if (call.is(_pin))
    here.pin(call);
  else if (call.is(_preview))
    here.preview(call);
  else if (call.is(_select))
    here.select(call);
  else if (call.is(_selected))
    here.selected(call);
}

const std::string &Graph::name() const {
  return _name;
}

// The image goes into the pins pins_for names, or, kept there already, shows again, each
// by the param set line of the pins part, so a save and the desk's file keep them (V06,
// V08), and the output panel holding them shows, as open shows a picture it opens.
// Refused for one no node of the view shown makes, naming the line that lists them.
void Graph::pin(VP::Call &call) {
  const std::string image(call.arguments().front());
  if (_pins.empty())
    throw std::runtime_error("this graph keeps no pins: it is in no desk's panel");
  const std::string_view shown = showing(call);
  if (!makes(call, shown, image))
    throw std::runtime_error(
        std::format("{} is no image a node of {} makes; info <node> lists a node's ports",
                    image,
                    VP::view_said(shown)));
  const VP::View *const own = call.view(_view);
  const std::string pins = own ? pins_for(*own, image) : _pins;
  const auto node = own ? std::ranges::find(own->nodes, pins, &VP::Node::name)
                        : std::vector<VP::Node>::const_iterator();
  std::vector<std::string> held = own && node != own->nodes.end()
                                      ? split_names(param_value(*node, holds_param))
                                      : std::vector<std::string>();
  if (std::ranges::find(held, image) == held.end()) {
    held.push_back(image);
    call.commands().send(std::format(
        "{}: param set {} {} {}", _view, pins, holds_param, joined_names(held)));
  }
  call.commands().send(
      std::format("{}: param set {} {} {}", _view, pins, shown_param, image));
  call.commands().send(std::format("{}: panel show {}", _view, pins));
  call.reply(std::format("pinned {} in the output panel", image));
}

// The pins of the desk keeping the image, else the first holding none, as an output
// panel split beside itself or its plus leaves them for a pin, else the desk's own.
std::string Graph::pins_for(const VP::View &own, std::string_view image) const {
  const std::string desk = _pins.substr(0, _pins.rfind('.') + 1);
  std::string empty;
  for (const VP::Node &node : own.nodes) {
    if (node.recipe != pins_recipe || !node.name.starts_with(desk))
      continue;
    const std::vector<std::string> kept = split_names(param_value(node, holds_param));
    if (std::ranges::find(kept, image) != kept.end())
      return node.name;
    if (kept.empty() && empty.empty() && node.name != _pins)
      empty = node.name;
  }
  return empty.empty() ? _pins : empty;
}

// The box shows the image in place of another it shows, its node's or a node's inside
// it, or, shown already, none,
// by the param set line of the graph's previews, so a save and the desk's file keep it
// (V06, V08): a box shows none until asked, as an image costs a pass a frame. Refused
// for an image of the view the graph runs in, whose own connections take its images, so
// the engine hands it none.
void Graph::preview(VP::Call &call) {
  if (call.arguments().front().find('/') != std::string_view::npos)
    return preview_code(call);
  const std::string image(call.arguments().front());
  if (call.arguments().size() > 1)
    throw std::runtime_error(std::format("{} is an image; rows go with a file of a node, "
                                         "as graph preview tone/Tone.comp 3-8",
                                         image));
  const std::string_view shown = showing(call);
  const std::string_view named = VP::view_said(shown);
  if (shown == _view)
    throw std::runtime_error(std::format(
        "the graph runs in {}, whose images only its own connections take; a box shows "
        "another view's, as the output panel does",
        named));
  if (!makes(call, shown, image))
    throw std::runtime_error(
        std::format("{} is no image a node of {} makes; info <node> lists a node's ports",
                    image,
                    named));
  // One a box at a time: the box of the level shown holding the node, or the node's own,
  // as at another level.
  const std::size_t at = box_holding(VP::port_node(image));
  const std::string_view box =
      at == no_box ? VP::port_node(image) : std::string_view(_boxes.boxes[at].name);
  const std::vector<std::string> asked = previews_now(call);
  const bool hides = std::ranges::find(asked, image) != asked.end();
  std::vector<std::string> previewed;
  for (const std::string &each : asked)
    if (!VP::within(entry_node(each), box))
      previewed.push_back(each);
  if (!hides)
    previewed.push_back(image);
  else
    _looks.erase(image); // shown again, it fills its box whole
  send_previews(call.commands(), previewed);
  call.reply(hides ? std::format("hid {} behind {}'s rows", image, box)
                   : std::format("showed {} behind {}'s rows", image, box));
}

// A file of a node of the view shown, by its path as file_in_view reads it, as a menu
// names it from where the prompt is: its rows behind its box's own, those a range names
// or from its first, in place of what the box showed, an image or code, one a box. Shown
// already and given no range, it hides them again; given one, it shows those rows, and a
// range past the file's last row is refused (A02). The path counts from the folder of
// the view shown, also while the graph shows a folder of it, as graph show went there:
// its boxes are then the folder's files, so the node is the view's, whose box shows the
// rows a level up. A file beside the manifest is the top node's, root's.
void Graph::preview_code(VP::Call &call) {
  const std::span<const std::string_view> words = call.arguments();
  const VP::View *const view = call.view(showing(call));
  if (!view || view->file.empty())
    throw std::runtime_error(std::format(
        "{} is no file of a node: the graph shows no view with a folder", words.front()));
  const std::filesystem::path folder = view->file.parent_path();
  const std::string file = file_in_view(call, folder, words.front());
  const std::string node = node_of_file(file);
  if ((node == VP::top_node && !VP::is_top(*view, node)) ||
      std::ranges::none_of(view->nodes,
                           [&](const VP::Node &each) { return each.name == node; }))
    throw std::runtime_error(std::format(
        "{} is no file of a node: a node's files are in its folder, as tone/Tone.comp",
        words.front()));
  std::string entry = file;
  if (words.size() > 1) {
    const RowRange range = range_of(words[1]);
    if (const std::size_t rows = row_count(call.files().read(
            (std::filesystem::absolute(folder) / file).lexically_normal().string()));
        range.first > rows)
      throw std::runtime_error(std::format(
          "{} has {} rows, so {} shows none of them", words.front(), rows, words[1]));
    std::format_to(
        std::back_inserter(entry), "{}{}-{}", range_mark, range.first, range.last);
  }
  const std::size_t at = box_holding(node);
  const std::string_view box =
      at == no_box ? std::string_view(node) : std::string_view(_boxes.boxes[at].name);
  const std::vector<std::string> asked = previews_now(call);
  const bool hides =
      words.size() == 1 && std::ranges::any_of(asked, [&](const std::string &each) {
        return file_entry(each).first == file;
      });
  std::vector<std::string> previewed;
  for (const std::string &each : asked)
    if (!VP::within(entry_node(each), box))
      previewed.push_back(each);
  if (!hides)
    previewed.push_back(entry);
  send_previews(call.commands(), previewed);
  call.reply(hides ? std::format("hid {}'s rows behind {}'s", file, box)
                   : std::format("showed {} behind {}'s rows", entry, box));
}

// A file a line names, as its path from the view's folder, as entry_path names it: given
// from the folder the line was typed at, as a menu names it from where the prompt is and
// open reads it, from the view's folder, or from where vulpen started; throws where the
// view's folder holds no such file.
std::string Graph::file_in_view(VP::Call &call,
                                const std::filesystem::path &folder,
                                std::string_view word) const {
  const std::filesystem::path base = std::filesystem::absolute(folder).lexically_normal();
  const std::filesystem::path given(word);
  for (const std::filesystem::path &whole :
       {std::filesystem::path(call.resolved(word)).lexically_normal(),
        (base / given).lexically_normal(),
        std::filesystem::absolute(given).lexically_normal()}) {
    const std::filesystem::path inside = whole.lexically_relative(base);
    if (inside.empty() || *inside.begin() == "..")
      continue;
    const std::vector<std::string> names =
        call.files().list(whole.parent_path().string());
    if (std::ranges::find(names, whole.filename().string()) != names.end())
      return entry_path(inside);
  }
  throw std::runtime_error(
      std::format("{} is no file in the folder of {}", word, base.generic_string()));
}

// The previews param as the line finds it, as the lines before it left it, those of its
// own frame too, as the param reaches the graph only at the next frame's bind (C02).
std::vector<std::string> Graph::previews_now(VP::Call &call) const {
  const VP::View *const own = call.view(_view);
  return own ? split_names(held_param(*own, _name, previews_param)) : _previewed;
}

// The view the graph shows as a line runs, as its cook finds it, so a line before its
// first cook, as a script's before any frame, acts on the view its desk is for.
std::string_view Graph::showing(VP::Call &call) const {
  return desk_view([&](std::string_view name) { return call.view(name); },
                   _project,
                   call.commands().current(),
                   _shown);
}

// Whether a node of the view shown makes an image, by node.port: from that view's ports
// as the line runs, while the line addresses it, as the terminal of the graph's desk
// does, so a script's line before any frame and one beside a hidden graph find what a
// node makes now; else as the graph's last cook read them.
bool Graph::makes(VP::Call &call, std::string_view shown, std::string_view image) const {
  if (call.view(shown) != &call.view())
    return std::ranges::find(_made, image) != _made.end();
  const std::string_view node = VP::port_node(image);
  return node.size() < image.size() &&
         std::ranges::any_of(call.ports(), [&](const VP::NodePort &port) {
           return port.kind == "image" && port.writes && port.node == node &&
                  port.name == image.substr(node.size() + 1);
         });
}

// The param set line of the graph's previews, or its unset for none, so a save and the
// desk's file keep them (V06, V08). The box interact names takes the pointer only over
// its image: left showing none, interact is unset too, so an image shown there later
// does not take the pointer at once.
void Graph::send_previews(VP::CommandPort &commands,
                          const std::vector<std::string> &previewed) const {
  commands.send(previewed.empty()
                    ? std::format("{}: param unset {} {}", _view, _name, previews_param)
                    : std::format("{}: param set {} {} {}",
                                  _view,
                                  _name,
                                  previews_param,
                                  joined_names(previewed)));
  if (_interact.empty())
    return;
  const auto shown = std::ranges::find_if(previewed, [&](const std::string &entry) {
    return VP::within(entry_node(entry), _interact);
  });
  if (shown == previewed.end() ||
      (shown->find('/') != std::string::npos && !drawn_alone(*shown)))
    commands.send(std::format("{}: param unset {} {}", _view, _name, interact_param));
}

// What the graph shows, whichever view its line addressed, as its button sends it.
void Graph::arrange(VP::Call &call) {
  arrange_anew(call.files());
  call.reply("laid the boxes shown out anew, from the graph alone");
}

const VP_VIEW::Place &Graph::place() const {
  return *_place;
}

bool Graph::focused(std::string_view focus) const {
  return focus == _name || std::ranges::find(_prompts, focus) != _prompts.end();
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

void Graph::select(VP::Call &call) {
  answer_selection(call, true);
}

void Graph::selected(VP::Call &call) {
  answer_selection(call, false);
}

// On the view the graph shows, the current one, as the terminals' lines go to it, so a
// line to any other is refused rather than acting where nobody looks.
void Graph::answer_selection(VP::Call &call, bool choosing) {
  const std::string shown(call.commands().current());
  if (call.view(shown) != &call.view())
    throw std::runtime_error(
        std::format("the graph shows {}, so its lines go there, as {}: select",
                    VP::view_said(shown),
                    shown));
  if (_selected_in != shown) // a selection in a view hosted before
    _selection.clear();
  const VP::View &view = call.view();
  // A node, a view it hosts, or a box shown that a line can name, as a file's or a
  // folder's.
  const auto boxed = [&](std::string_view name) {
    const auto &children = view.children;
    return std::ranges::find(view.nodes, name, &VP::Node::name) != view.nodes.end() ||
           std::ranges::find(children, name, &VP::Child::name) != children.end() ||
           std::ranges::any_of(_boxes.boxes, [&](const Box &box) {
             return box.name == name && nameable(box.name);
           });
  };
  if (choosing) {
    std::vector<std::string> chosen;
    for (const std::string_view name : call.arguments()) {
      if (!boxed(name))
        throw std::runtime_error(std::format(
            "no node, view it hosts or box the graph shows is named {}; ls lists the "
            "nodes",
            name));
      if (std::ranges::find(chosen, name) == chosen.end())
        chosen.emplace_back(name);
    }
    for (const std::string &name : chosen)
      raise(name);
    _selection = std::move(chosen);
    _selected_in = shown;
    std::string named;
    for (const std::string &name : _selection)
      named.append(named.empty() ? "" : ", ").append(name);
    call.reply(named.empty() ? "let go of the selection" : "selected " + named);
  } else {
    std::size_t named = 0;
    for (const std::string &name : _selection)
      if (const auto box = std::ranges::find(_boxes.boxes, name, &Box::name);
          box != _boxes.boxes.end()) {
        call.reply(line_name(static_cast<std::size_t>(box - _boxes.boxes.begin())));
        ++named;
      } else if (boxed(name)) {
        call.reply(name);
        ++named;
      }
    if (named == 0)
      call.reply("nothing is selected");
  }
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
  const bool chosen = _selected_in == _shown && !_selection.empty();
  if ((key == "delete" || key == "backspace") && chosen) {
    erase(frame, key == "delete");
  } else if (const glm::ivec2 way = arrow_of(key); way != glm::ivec2(0) && chosen) {
    nudge(frame, way);
  } else if (key == undo_key && _control) {
    undo(frame, _shift);
  } else if (key == "escape" && chosen) {
    frame.commands().send(std::format("{}: select", _shown));
  } else if (key == "escape") {
    frame.commands().send("focus");
  } else if (key == PanZoom::home_key) {
    _left.clear();
    _homing = true;
  } else if (key == leave_key) {
    leave(frame);
    _left.clear(); // the level up shows from home, as h shows it; the wheel's, in focus
  } else if (key == enter_key) {
    go_in(frame);
  } else if (key == every_key && _control) {
    std::vector<std::string> every;
    for (const Box &box : _boxes.boxes)
      every.push_back(box.name);
    select(frame.commands(), every);
  }
}

// The box selected last that has an inside, or the one under the pointer; what lies
// outside, which has none, goes up a level only by , or the wheel.
void Graph::go_in(VP::Cook &frame) {
  for (auto name = _selection.rbegin();
       name != _selection.rend() && _selected_in == _shown;
       ++name)
    if (const auto found = std::ranges::find(_boxes.boxes, *name, &Box::name);
        found != _boxes.boxes.end() && found->role &&
        enter(frame, static_cast<std::size_t>(found - _boxes.boxes.begin())))
      return;
  if (const std::size_t at = hit(_pointer); at != no_box && _boxes.boxes[at].role)
    enter(frame, at);
}

// The box graph show asked for in the middle of the area, kept there as home is kept:
// again as each reading lays the level out anew, as a folder's files and relations come
// frames after its folders, until a person moves the graph. Selected the first time a box
// shows it.
void Graph::show_asked(VP::Cook &frame) {
  const std::size_t at = box_of(_showing);
  if (at >= _layout.placed().size())
    return;
  fit_box(_layout.placed()[at]);
  if (!std::exchange(_showing_selected, true))
    select(frame.commands(), std::span(&_boxes.boxes[at].name, 1));
}

// A box as home shows all of them: at the font's zoom, so its text is the editor's, or as
// much farther as it needs to fit the area, wide or tall, with home's margin round it;
// never farther than home. Whole pixels, as home's, so text at the font's zoom stays
// sharp.
void Graph::fit_box(const Placed &placed) {
  const glm::vec2 room(_area->extent);
  const glm::vec2 size = glm::max(glm::vec2(placed.extent), 1.0f);
  const glm::vec2 fits = glm::max(room - 2.0f * glm::vec2(margin_of()), 1.0f) / size;
  _pan_zoom.zoom = std::max(std::min({_drawn, fits.x, fits.y}), _home_zoom);
  const glm::vec2 centre = glm::vec2(placed.at) + size / 2.0f;
  _pan_zoom.pan = glm::round(room / 2.0f - centre * _pan_zoom.zoom);
}

// The box a level shows a thing in: a node's or a view's by its name, a folder's or a
// file's by its path, and a file paired with its header by the header's box, which
// shows it in a row; no_box for none.
std::size_t Graph::box_of(std::string_view left) const {
  const bool folders = !_relations->folder.empty();
  const auto names = [&](const std::filesystem::path &file) {
    return !file.empty() && same_place(file, left);
  };
  for (std::size_t at = 0; at < _boxes.boxes.size(); ++at)
    if ((folders ? same_place(folder_of(at), left) : _boxes.boxes[at].name == left) ||
        names(_boxes.boxes[at].opens) ||
        std::ranges::any_of(rows_in(_boxes, at), names, &BoxRow::opens))
      return at;
  return no_box;
}

// The box left shown in the middle of the pointer, or of the area with the pointer out
// of it, as near as two steps of the wheel short of going into it, but never farther
// than home. Home stays as near as home was, so the steps to go up again stay as many.
void Graph::focus(std::string_view left) {
  const std::size_t at = box_of(left);
  if (at >= _layout.placed().size())
    return;
  const Placed &placed = _layout.placed()[at];
  _pan_zoom.zoom = std::max(std::min(enter_zoom, PanZoom::most) * _drawn /
                                std::pow(PanZoom::step, static_cast<float>(focus_steps)),
                            _home_zoom);
  const glm::vec2 middle = inside(*_area, _pointer) ? _pointer
                                                    : glm::vec2(_area->offset) +
                                                          glm::vec2(_area->extent) / 2.0f;
  const glm::vec2 centre = glm::vec2(placed.at) + glm::vec2(placed.extent) / 2.0f;
  _pan_zoom.pan = middle - glm::vec2(_area->offset) - centre * _pan_zoom.zoom;
}

// A box as a line names it, as its menu's lines do: a node, a view or a folder no node
// names yet by its name, a file or a folder by its path.
std::string Graph::line_name(std::size_t at) const {
  const Box &box = _boxes.boxes[at];
  if (box.view || box.stray || box.role == VP_VIEW::role("node"))
    return box.name;
  if (!box.opens.empty())
    return typed_path(box.opens);
  if (box.folder)
    return typed_path(folder_of(at));
  return box.name;
}

std::filesystem::path Graph::folder_of(std::size_t box) const {
  return folder_path(_relations->top, _boxes.boxes[box].name);
}

// The tab names the view, which shows from home. A selection in another view goes, and
// the boxes are built anew, as another view may have taken the place in memory of the
// one they were built from.
void Graph::show(std::string_view name) {
  _shown = name;
  _heating.stale();
  if (_selected_in != name)
    _selection.clear();
  _tab_named = false;
  _homing = true;
  _grab.reset();
  _select_from.reset();
  _built_edited = nullptr;
  _built_flat = nullptr;
}

// What the boxes shown keep in an .ini: a view's, beside its manifest, or a folder's, at
// the top of its repository, as `.vulpen/` there, which every folder of the repository
// shares, its boxes named by their paths; read again as what shows moves to another.
// An .ini that holds a mistake is named in the log and kept as it is, so no save writes
// over what a person typed; the graph then lays the boxes out from the graph alone.
void Graph::arrange(VP::Cook &frame, const std::filesystem::path &beside) {
  const std::filesystem::path folder = beside.empty() ? beside : beside / kept_folder;
  if (const std::string ini =
          folder.empty() ? std::string() : (folder / kept_file).string();
      ini != _ini)
    _ini = ini;
  else
    return;
  _arranged = {};
  _refused = false;
  _raised.clear();
  _laid = false;
  const std::vector<std::string> kept =
      folder.empty() ? std::vector<std::string>{} : frame.files().list(folder.string());
  if (std::ranges::find(kept, kept_file) == kept.end())
    return;
  try {
    _arranged = arranged_of(frame.files().read(_ini));
  } catch (const std::runtime_error &mistake) {
    _arranged = {};
    _refused = true;
    frame.log(VP::Level::error,
              std::format("{}; the graph lays the boxes out from the graph alone, and "
                          "keeps the file as it is",
                          mistake.what()));
  }
}

// A box pressed may be one the boxes no longer hold. A level shown anew starts at home,
// and one still at home goes there again, as the relations arriving after its boxes may
// widen it or order its columns anew. A folder always shows its own inside, as the
// relations part reads a folder a level at a time; the paths past it are named from the
// folder holding it, and a view's from its folder.
void Graph::build(VP::FilePort &files,
                  const VP::View *edited,
                  const VP::View *flat,
                  std::span<const VP::NodePort> ports) {
  const std::string &folder = _relations->folder;
  if (_inside != _built_inside || folder != _built_folder || _at_home)
    _homing = true;
  _built_edited = edited;
  _built_flat = flat;
  _built_inside = _inside;
  _built_folder = folder;
  _built_changes = _relations->changes;
  _built_git = _git ? _git->changes : 0;
  _built_hosted = _hosted;
  _built_ports = ports;
  _built_extras = _extras;
  _heating.stale();
  _boxes = {};
  _hovered_curves.clear();
  _code.clear(); // read anew, as a change of the view's files builds the boxes anew
  _alone_refused.clear();
  // A folder shown in the view's place holds its files, not the view's nodes.
  _lone = folder.empty() && flat ? lone_stages(*flat) : std::vector<std::string>();
  _panning = no_box;
  if (edited && flat && (folder.empty() || !flat->nodes.empty())) {
    _base = folder.empty() ? edited->file.parent_path()
                           : std::filesystem::path(folder).parent_path();
    _boxes = boxes_of(*edited,
                      *flat,
                      folder.empty() ? _inside : flat->nodes.front().name,
                      _relations->relations,
                      _hosted,
                      _base,
                      !folder.empty(),
                      folder.empty() ? strays_of(files, *edited, _inside)
                                     : std::vector<std::string>(),
                      ports,
                      _git,
                      _extras);
  }
  draw_order(_boxes, _raised, _order);
  _tab_named = false;
  place(edited, flat);
  _laid = false;
  _grab.reset();
}

// The view again, in place of the folder the relations part reads.
void Graph::show_view(VP::CommandPort &commands) const {
  commands.send(
      std::format("{}: param unset {} folder", _relations->view, _relations->node));
}

// A folder's inside, which the relations part reads, in place of what shows.
void Graph::show_folder(VP::CommandPort &commands,
                        const std::filesystem::path &folder) const {
  commands.send(std::format("{}: param set {} folder {}",
                            _relations->view,
                            _relations->node,
                            folder.generic_string()));
}

// The tab names where the graph is, a word a level, joined as one tab, a press on a word
// going there as cd and the inside param go: its own word for the view vulpen started
// with, a copy's numbered, then the views hosting the view shown, that view and the nodes
// whose inside shows, or the folders down to the one shown, from the folder holding its
// repository's top, so the repository's name leads them. Where it is takes no line. A
// press types the line in this graph's terminal, so its path counts from that terminal's
// folder, as the prompt's do. The tab's close mark takes the graph away while another of
// its desk stays, else hides its panel, as a terminal's own tab's does. It names the view
// the graph runs in, as the panel's close mark does: the docking finds a node inside a
// recipe, as this one inside its graph-editor, only by a line to its own view, and a
// press goes to the current one.
void Graph::name_tab(VP::Cook &frame) {
  _tabs->clear();
  const auto word = [&](std::string label, std::string line) {
    _tabs->push_back({.label = std::move(label),
                      .command = std::move(line),
                      .current = true,
                      .joined = !_tabs->empty()});
  };
  const std::filesystem::path typed_at =
      _prompts.empty() ? std::filesystem::path(_place->folder)
                       : prompt_folder(_prompt_own,
                                       frame.commands().current(),
                                       [&](std::string_view v) { return frame.view(v); });
  const std::filesystem::path prompt =
      typed_at.empty() ? std::filesystem::current_path() : typed_at;
  const auto cd = [&](const std::filesystem::path &folder) {
    return std::format("cd {}", typed_path(folder, prompt));
  };
  const VP::View *const top = frame.view("");
  const std::string_view copy = copy_number(_name);
  word(std::format("{}{}{}", _kind, copy.empty() ? "" : " ", copy),
       top ? cd(top->file.parent_path()) : std::string());
  if (const std::filesystem::path folder(_relations->folder); !folder.empty()) {
    std::filesystem::path at = std::filesystem::path(_relations->top).parent_path();
    for (const std::filesystem::path &name : folder.lexically_relative(at)) {
      at /= name;
      word(std::format("{}{}", _tabs->size() == 1 ? " - " : "/", name.generic_string()),
           cd(at));
    }
  } else {
    std::vector<std::string> views; // the view shown, after the views hosting it
    for (std::optional<std::string> view = _shown; view && !view->empty();
         view = host_of(frame, *view))
      views.insert(views.begin(), *view);
    for (const std::string &view : views)
      if (const VP::View *const hosted = frame.view(view))
        word(std::format(" - {}", view), cd(hosted->file.parent_path()));
    const std::string_view scope = _boxes.scope;
    for (std::size_t from = 0; from < scope.size();) {
      const std::size_t end = std::min(scope.find('.', from), scope.size());
      word(std::format("{}{}", from == 0 ? " - " : ".", scope.substr(from, end - from)),
           std::format("{}: param set {} inside {}", _view, _name, scope.substr(0, end)));
      from = end + 1;
    }
  }
  _tabs->back().command.clear();
  _tabs->back().close = std::format("{}: panel hide {}", _view, _name);
}

// All the graph draws in the middle of the area, a margin round it, whatever the area's
// shape: at the font's zoom, so the boxes' text is the size the editor's is, the font's
// glyphs one to one, or as much farther as it needs to fit, wide or tall. Whole pixels
// from the area's top left, so text at the font's zoom stays as sharp as the font made.
void Graph::home() {
  _pan_zoom.home();
  _homed = _area->extent;
  const std::optional<std::pair<glm::vec2, glm::vec2>> drawn = reach();
  if (!drawn)
    return;
  const auto [low, high] = *drawn;
  const glm::vec2 room(_area->extent);
  const glm::vec2 size = glm::max(high - low, 1.0f);
  const glm::vec2 fits = glm::max(room - 2.0f * glm::vec2(margin_of()), 1.0f) / size;
  _pan_zoom.zoom = std::min({_drawn, fits.x, fits.y});
  _pan_zoom.pan =
      glm::round((room - size * _pan_zoom.zoom) / 2.0f - low * _pan_zoom.zoom);
}

// The top left and the bottom right of what the graph draws, on the ground: its boxes,
// and the wires of the layers shown, whose channels run above, below and beside the
// boxes; none without a box.
std::optional<std::pair<glm::vec2, glm::vec2>> Graph::reach() const {
  const std::span<const Placed> placed = _layout.placed();
  if (placed.empty())
    return std::nullopt;
  glm::vec2 low(placed.front().at);
  glm::vec2 high = low;
  for (const Placed &box : placed) {
    low = glm::min(low, glm::vec2(box.at));
    high = glm::max(high, glm::vec2(box.at + glm::ivec2(box.extent)));
  }
  const std::span<const Route> routes = _layout.routes();
  for (std::size_t end = 0; end < routes.size(); ++end)
    if (layer_shown(end))
      for (const Waypoint &point :
           _layout.waypoints().subspan(routes[end].first, routes[end].count)) {
        low = glm::min(low, point.at);
        high = glm::max(high, point.at);
      }
  return std::pair(low, high);
}

// The font's zoom, as zoom in changes it, is the graph's too, as a browser's zoom is the
// page's: the boxes keep their size on the ground, laid out in the font's cell at zoom 1,
// and the graph draws as much nearer or farther as the font's glyphs grew wide, so at
// home its text is the editor's, glyph for glyph, and control with + never changes how a
// box fits the ground's lines. At home it goes home again, as the panels' bars grow with
// the text; elsewhere it zooms about the area's middle.
void Graph::follow_font() {
  const float drawn =
      static_cast<float>(_font->font.cell.x) / static_cast<float>(_font->font.base.x);
  if (drawn == _drawn)
    return;
  const float by = drawn / std::exchange(_drawn, drawn);
  const glm::vec2 middle = glm::vec2(_area->extent) / 2.0f;
  _pan_zoom.pan = glm::round(middle - (middle - _pan_zoom.pan) * by);
  _pan_zoom.zoom *= by;
  _home_zoom *= by;
  _homing = _homing || _at_home;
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
      drag(event.at);
    } else if (_zooming && room) {
      turn(frame, (event.at.x - _pointer.x) / PanZoom::drag_step, *_zooming);
    } else if (_dragging) {
      _pan_zoom.pan += event.at - _pointer;
      _at_home = false;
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
        !on_interacting(_pointer) && context(frame) && _menu_shown.empty())
      _menu_asked = _typed->focus;
  } else if (event.kind == VP::Event::Kind::button && event.name == "middle") {
    if (!event.down)
      _zooming.reset();
    else if (room && inside(*_area, _pointer) && !_grab && !_dragging && !_select_from &&
             !on_interacting(_pointer))
      _zooming = _pointer;
  } else if (event.kind == VP::Event::Kind::wheel && room && inside(*_area, _pointer)) {
    // With control over a box's image, the image zooms about the pointer; over one
    // that takes the pointer, its project turns it, as the hand gives it.
    if (on_interacting(_pointer))
      return;
    if (const std::size_t at = _control ? image_under(_pointer) : no_box; at != no_box) {
      const VP_VIEW::Rect shows = preview_of(at);
      _looks[*shown_in(at)].wheel(event.turn.y,
                                  (_pointer - glm::vec2(shows.offset)) /
                                      glm::max(glm::vec2(shows.extent), glm::vec2(1.0f)));
    } else {
      turn(frame, event.turn.y, _pointer);
    }
  } else if (event.kind == VP::Event::Kind::key && event.name == "shift") {
    _shift = event.down;
    if (_grab && room)
      drag(_pointer); // locked to an axis, or let go of it, where the pointer is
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
  if (const std::size_t at = toggle_under(_pointer); at != no_box) {
    frame.commands().send(
        _boxes.boxes[at].name == _interact
            ? std::format("{}: param unset {} {}", _view, _name, interact_param)
            : std::format("{}: param set {} {} {}",
                          _view,
                          _name,
                          interact_param,
                          _boxes.boxes[at].name));
    return;
  }
  if (on_interacting(_pointer)) {
    _handing = !focusing; // its drag goes on handing, past the image, until let go
    return;
  }
  if (const std::size_t at = _control ? image_under(_pointer) : no_box; at != no_box) {
    _panning = at; // its image goes with the pointer until let go
    return;
  }
  const bool chosen_here = _selected_in == _shown && !_selection.empty();
  const Under pressed_at = under(_pointer);
  if (pressed_at.corner || pressed_at.divider) {
    grab_corner(frame, pressed_at, focusing);
    return;
  }
  if (const std::size_t at = pressed_at.box; at != no_box) {
    if (presses == 2 && (open(frame, at) || enter(frame, at)))
      return;
    const Box &pressed = _boxes.boxes[at];
    std::vector<std::string> chosen;
    if (_selected_in == _shown)
      chosen = _selection;
    const bool was = selected(pressed.name);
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
                 .at = _layout.placed()[at].at};
    // The boxes the selection holds, or the held one will, so a drag in the frame of the
    // press moves them too.
    for (std::size_t box = 0; box < _boxes.boxes.size(); ++box)
      if (was || !focusing
              ? selected(_boxes.boxes[box].name)
              : std::ranges::find(chosen, _boxes.boxes[box].name) != chosen.end())
        _grab->moving.emplace_back(box, _layout.placed()[box].offset);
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
    select(commands, nodes);
}

// Of what the pointer is on: a box, or a row of it naming a file or a folder; a curve, a
// connection's or a relation's, which names the files at its ends; or the ground. A box
// selected among others names every box selected of its kind, whose lines run once for
// each. A name a line cannot carry, as one holding a blank, opens the ground's instead.
bool Graph::context(VP::Cook &frame) {
  std::string kind;
  std::vector<std::string> names;
  if (const std::size_t at = under(_pointer).box; at != no_box) {
    std::string name;
    std::tie(kind, name) = menu_of(frame, at, true);
    names.push_back(std::move(name));
    if (_selected_in == _shown && _selection.size() > 1 &&
        selected(_boxes.boxes[at].name))
      for (const std::string &chosen : _selection)
        if (const auto box = std::ranges::find(_boxes.boxes, chosen, &Box::name);
            box != _boxes.boxes.end())
          if (auto [other, named] = menu_of(
                  frame, static_cast<std::size_t>(box - _boxes.boxes.begin()), false);
              (other == kind || (node_kind(other) && node_kind(kind))) &&
              std::ranges::find(names, named) == names.end())
            names.push_back(std::move(named));
    // In the order they were selected, so a pair's first is the one selected first.
    std::ranges::stable_sort(names, {}, [&](const std::string &each) {
      return std::ranges::find(_selection, each) - _selection.begin();
    });
    kind = kind_of_several(kind, names.size());
  } else if (!_hovered_curves.empty() && _built_flat) {
    const End &end = _boxes.ends[_hovered_curves.front().second];
    if (end.layer == VP_VIEW::Layer::flow && end.wire < _built_flat->connections.size()) {
      kind = "connection";
      names.push_back(_built_flat->connections[end.wire].name);
    } else if (end.layer != VP_VIEW::Layer::flow) {
      kind = "relation";
      for (const auto &[box, row] :
           {std::pair(end.from, end.from_row), std::pair(end.to, end.to_row)})
        if (const std::filesystem::path &opens = row < _boxes.boxes[box].rows
                                                     ? rows_in(_boxes, box)[row].opens
                                                     : _boxes.boxes[box].opens;
            !opens.empty())
          names.push_back(typed_path(opens));
    }
  }
  std::erase_if(names, [](const std::string &name) { return !nameable(name); });
  if (names.empty()) {
    std::string name;
    std::tie(kind, name) = ground(frame);
    if (name.empty() || !nameable(name))
      return false;
    names.push_back(std::move(name));
  }
  // A background's menu ends with what the terminal does for the whole project, muted.
  std::string line =
      std::format("menu {}{} for", kind, background(kind) ? " project" : "");
  for (const std::string &name : names)
    line.append(" ").append(name);
  frame.commands().send(line);
  return true;
}

// What kind of thing a box is, as menu.ini names it, and its name as a line takes it;
// with by_row, the row under the pointer: one naming a file or a folder, a port of a
// node, by the side the pointer is on, loose or joined, as node.port, or a node inside,
// by its name. A view's manifest at its top is one, as is a folder that holds a project.
std::pair<std::string, std::string>
Graph::menu_of(VP::Cook &frame, std::size_t at, bool by_row) const {
  const Box &box = _boxes.boxes[at];
  const std::size_t row = by_row ? row_under(at) : title_row;
  if (row != title_row && row < box.rows) {
    const BoxRow &under = rows_in(_boxes, at)[row];
    if (!under.opens.empty())
      return path_kind(frame, under.opens);
    if (!under.node.empty())
      return node_menu(frame, under.node);
    if (row < box.ports && box.role == VP_VIEW::role("node")) {
      const Placed &placed = _layout.placed()[at];
      const float middle = on_screen(glm::vec2(placed.at)).x +
                           static_cast<float>(placed.extent.x) * _pan_zoom.zoom / 2.0f;
      const bool right =
          under.text.empty() || (!under.written.empty() && _pointer.x >= middle);
      const bool joined = (right ? under.written_layers : under.read_layers) != 0;
      return {joined ? "joined" : "port",
              std::format("{}.{}", box.name, right ? under.written : under.text)};
    }
  }
  if (box.view)
    return {"view", box.name};
  if (box.stray)
    return {"stray", box.name};
  if (box.role == VP_VIEW::role("node"))
    return node_menu(frame, box.name);
  if (!box.opens.empty())
    return path_kind(frame, box.opens);
  if (box.folder)
    return path_kind(frame, folder_of(at));
  return ground(frame);
}

// A node, one a person made or one a drop copied, which a sync brings up to its recipe.
std::pair<std::string, std::string> Graph::node_menu(VP::Cook &frame,
                                                     std::string_view name) const {
  const VP::View *const view = frame.view(_shown);
  const auto node = view ? std::ranges::find(view->nodes, name, &VP::Node::name)
                         : std::vector<VP::Node>::const_iterator();
  const bool dropped =
      view && node != view->nodes.end() && node->recipe.find('@') != std::string::npos;
  return {dropped ? "dropped" : "node", std::string(name)};
}

// A file, the manifest of the view shown, a folder, or a folder holding a project, which
// view load hosts.
std::pair<std::string, std::string>
Graph::path_kind(VP::Cook &frame, const std::filesystem::path &path) const {
  const VP::View *const view = _relations->folder.empty() ? frame.view(_shown) : nullptr;
  if (view && path.lexically_normal() == view->file.lexically_normal())
    return {"manifest", typed_path(path)};
  if (!folder_named(frame.files(), path))
    return {"file", typed_path(path)};
  const std::vector<std::string> names = frame.files().list(path.string());
  const bool project =
      std::ranges::find(names, std::string(manifest_name)) != names.end();
  return {project ? "project-folder" : "folder", typed_path(path)};
}

// The level shown: a folder's, by its path, a node's inside, by the node's name, or a
// view's top, by its folder; none for a view with no folder.
std::pair<std::string, std::string> Graph::ground(VP::Cook &frame) const {
  if (!_relations->folder.empty())
    return {"level", typed_path(_relations->folder)};
  if (!_inside.empty())
    return {"inside", _inside};
  const VP::View *const view = frame.view(_shown);
  if (!view || view->file.empty())
    return {};
  return {"ground", typed_path(view->file.parent_path())};
}

// A corner pressed selects its box as a press on it does, held while the press gives the
// graph the focus, and grabs the corner of it and, were it selected already, of every
// other box selected, which a drag pulls alike.
void Graph::grab_corner(VP::Cook &frame, const Under &under, bool focusing) {
  const Box &pressed = _boxes.boxes[under.box];
  const bool was = selected(pressed.name);
  if (!was)
    select_after(frame.commands(), {pressed.name}, focusing);
  _grab = Grab{.box = under.box,
               .from = _pointer,
               .corner = under.corner,
               .divider = under.divider};
  const std::span<const Placed> placed = _layout.placed();
  const auto pull = [&](std::size_t at) {
    _grab->pulled.push_back({.box = at,
                             .offset = placed[at].offset,
                             .at = placed[at].at,
                             .extent = glm::ivec2(placed[at].extent),
                             .least = glm::ivec2(placed[at].least),
                             .natural = glm::ivec2(placed[at].natural),
                             .split = placed[at].split,
                             .split_natural = placed[at].split_natural,
                             .rows_natural = placed[at].rows_natural,
                             .preview_natural = placed[at].preview_natural});
  };
  pull(under.box);
  for (std::size_t at = 0; was && !under.divider && at < placed.size(); ++at)
    if (at != under.box && selected(_boxes.boxes[at].name))
      pull(at);
}

// Once the pointer moved a few pixels, so a press that wobbles is still a press. The
// first drag places every box of the view where it shows, so a box moved moves no other,
// and a node added later shows under the boxes placed. While shift is held, the boxes
// move left and right or up and down alone.
void Graph::drag(glm::vec2 to) {
  Grab &grab = *_grab;
  const std::span<const Placed> placed = _layout.placed();
  if (grab.box >= placed.size() ||
      (!grab.moved && glm::length(to - grab.from) < drag_least))
    return;
  if (grab.divider) {
    move_divider(to);
    return;
  }
  if (grab.corner) {
    pull(to);
    return;
  }
  if (!grab.moved) {
    remember();
    place_all();
  }
  grab.moved = true;
  const glm::vec2 moved = (to - grab.from) / _pan_zoom.zoom;
  // The box grabbed snaps to the ground's lines, the others going as far; with shift,
  // along the axis it went farther on alone, the other as it was.
  glm::ivec2 by{line_near(static_cast<float>(grab.at.x) + moved.x) - grab.at.x,
                line_near(static_cast<float>(grab.at.y) + moved.y) - grab.at.y};
  if (_shift)
    (std::abs(moved.x) >= std::abs(moved.y) ? by.y : by.x) = 0;
  for (const auto &[box, offset] : grab.moving)
    _arranged.places.insert_or_assign(_boxes.boxes[box].name, offset + by);
  _laid = false; // so this frame shows them there
}

// The corner grabbed follows the pointer and the opposite one stays, its edges snapping
// to the ground's lines, or to the size the box's rows need where that lies nearer, and
// a line farther at a time while the box would be smaller than the least any box may
// be; every other box selected changes as much, down to its own least. A size its rows
// need anyway leaves the .ini. A left or a top corner moves the boxes too. The first
// pull places every box where it shows, as a drag does, so a box made larger moves no
// other.
void Graph::pull(glm::vec2 to) {
  Grab &grab = *_grab;
  const glm::bvec2 corner = *grab.corner;
  if (!grab.moved) {
    remember();
    place_all();
  }
  const glm::vec2 by = (to - grab.from) / _pan_zoom.zoom;
  const Pulled &first = grab.pulled.front();
  glm::ivec2 low = first.at;
  glm::ivec2 high = first.at + first.extent;
  for (const int axis : {0, 1}) {
    std::int32_t &edge = corner[axis] ? low[axis] : high[axis];
    const std::int32_t natural =
        corner[axis] ? high[axis] - first.natural[axis] : low[axis] + first.natural[axis];
    const float wanted = static_cast<float>(edge) + by[axis];
    const std::int32_t line = line_near(wanted);
    edge = std::abs(wanted - static_cast<float>(natural)) <
                   std::abs(wanted - static_cast<float>(line))
               ? natural
               : line;
    if (const std::int32_t short_by = first.least[axis] - (high[axis] - low[axis]);
        short_by > 0)
      edge += (corner[axis] ? -1 : 1) * (short_by + line_spacing - 1) / line_spacing *
              line_spacing;
  }
  for (const Pulled &pulled : grab.pulled) {
    glm::ivec2 from = pulled.at + (low - first.at);
    glm::ivec2 end = pulled.at + pulled.extent + (high - first.at - first.extent);
    for (const int axis : {0, 1})
      if (corner[axis])
        from[axis] = std::min(from[axis], end[axis] - pulled.least[axis]);
      else
        end[axis] = std::max(end[axis], from[axis] + pulled.least[axis]);
    const std::string &name = _boxes.boxes[pulled.box].name;
    if (pulled.split < pulled.extent.y)
      keep_preview(pulled, from, end, corner.y);
    else if (end - from == pulled.natural)
      _arranged.sizes.erase(name);
    else
      _arranged.sizes.insert_or_assign(name, end - from);
    if (corner.x || corner.y)
      _arranged.places.insert_or_assign(name, pulled.offset + (from - pulled.at));
  }
  grab.moved = true;
  _laid = false;
}

// A box showing a preview, as a corner pulls it from one rect to another: a top corner
// moves the top of its rows' part, a bottom one the bottom of its preview, so what lies
// at the edge pulled grows. Its width is its own, previewing or not, kept with its size;
// the heights of its rows and its preview are kept apart, so the box is as it was once
// the preview goes. Each leaves the .ini where it is as the box starts.
void Graph::keep_preview(const Pulled &pulled,
                         glm::ivec2 from,
                         glm::ivec2 end,
                         bool top) {
  const auto least = static_cast<std::int32_t>(preview_least * _laid_cell.y);
  const std::int32_t total = end.y - from.y;
  const std::int32_t below = pulled.extent.y - pulled.split;
  const std::int32_t split = std::clamp(top ? total - below : pulled.split,
                                        least_of(_laid_cell).y,
                                        std::max(least_of(_laid_cell).y, total - least));
  const std::string &name = _boxes.boxes[pulled.box].name;
  const auto sized = _arranged.sizes.find(name);
  const glm::ivec2 own(end.x - from.x,
                       sized == _arranged.sizes.end() ? pulled.rows_natural
                                                      : sized->second.y);
  if (own == glm::ivec2(pulled.natural.x, pulled.rows_natural))
    _arranged.sizes.erase(name);
  else
    _arranged.sizes.insert_or_assign(name, own);
  if (const glm::ivec2 heights(split, total - split);
      heights == glm::ivec2(pulled.split_natural, pulled.preview_natural))
    _arranged.previews.erase(name);
  else
    _arranged.previews.insert_or_assign(name, heights);
}

// The divider over a box's preview follows the pointer, snapping to whole rows above it,
// the box as tall as it was, so its rows' part and its preview share that: kept as
// keep_preview keeps a pull. The box's place is its own, so no other box moves.
void Graph::move_divider(glm::vec2 to) {
  Grab &grab = *_grab;
  if (!grab.moved)
    remember();
  const Pulled &pulled = grab.pulled.front();
  const float wanted =
      static_cast<float>(pulled.split) + (to.y - grab.from.y) / _pan_zoom.zoom;
  const std::int32_t split =
      Layout::split_near(pulled.rows_natural, pulled.extent.y, wanted, _laid_cell);
  const glm::ivec2 from = pulled.at;
  Pulled shared = pulled;
  shared.split = split;
  keep_preview(shared, from, from + pulled.extent, false);
  grab.moved = true;
  _laid = false;
}

// The boxes selected a line of the ground over, the one selected last onto the next line
// that way and the others as far, as a drag takes them; saved at once. Where that box is
// comes from its place, which the presses before it this frame moved, as the boxes are
// laid out again only after the keys.
void Graph::nudge(VP::Cook &frame, glm::ivec2 way) {
  const std::span<const Placed> placed = _layout.placed();
  const auto at_box = [&](std::string_view name) {
    return static_cast<std::size_t>(std::ranges::find(_boxes.boxes, name, &Box::name) -
                                    _boxes.boxes.begin());
  };
  const auto lead = std::ranges::find_if(
      _selection.rbegin(), _selection.rend(), [&](const std::string &name) {
        return at_box(name) < placed.size();
      });
  if (lead == _selection.rend())
    return;
  remember();
  place_all();
  const Placed &laid = placed[at_box(*lead)];
  const glm::ivec2 at = laid.at - laid.offset + _arranged.places.at(*lead);
  glm::ivec2 by{};
  for (const int axis : {0, 1})
    if (way[axis] != 0)
      by[axis] = line_past(at[axis], way[axis]) - at[axis];
  for (const Box &box : _boxes.boxes)
    if (const auto place = _arranged.places.find(box.name);
        place != _arranged.places.end() && selected(box.name))
      place->second += by;
  _laid = false;
  _at_home = false;
  save(frame);
}

// Before a change of where the boxes are: the history of the .ini keeps what was
// arranged, and what was taken back goes, as an editor's redo does.
void Graph::remember() {
  History &history = _histories[_ini];
  history.undone.push_back({_arranged, _lines});
  if (history.undone.size() > undo_room)
    history.undone.erase(history.undone.begin());
  history.redone.clear();
}

// What was arranged before the last change, or with again the change taken back last,
// laid out and saved at once, as the change was; or, when a line a person ran came after
// it, undo or redo of that line, run in the terminal through its type as a key's line is,
// or in the current view with no terminal, so a node the graph's Delete key took comes
// back as a box moved does.
void Graph::undo(VP::Cook &frame, bool again) {
  History &history = _histories[_ini];
  std::vector<Placing> &from = again ? history.redone : history.undone;
  std::vector<Placing> &to = again ? history.undone : history.redone;
  const std::size_t lines = frame.commands().done();
  const bool line = again ? from.empty() || from.back().lines > lines
                          : lines > 0 && (from.empty() || from.back().lines < lines);
  if (line) {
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
  if (from.empty() || _grab)
    return;
  to.push_back({std::exchange(_arranged, std::move(from.back().arranged)), lines});
  from.pop_back();
  _laid = false;
  _at_home = false;
  save(frame);
}

// A switch of what shows, as extras, moves no box: each box shown is placed where it
// shows and saved, as a first drag places them, and the graph stays where a person sees
// it, so the boxes the switch hides come back where they were and those it leaves stay;
// only arrange lays them out anew. Only while the boxes shown are the ones laid out, as
// a level shown anew has none placed yet.
void Graph::keep_places(VP::Cook &frame) {
  if (!_laid || _boxes.boxes.empty() || _layout.placed().size() != _boxes.boxes.size())
    return;
  place_all();
  _at_home = false;
  save(frame);
}

// Every box where it shows now, unless it was placed already, so a box moved moves no
// other.
void Graph::place_all() {
  const std::span<const Placed> placed = _layout.placed();
  for (std::size_t at = 0; at < placed.size(); ++at)
    _arranged.places.try_emplace(_boxes.boxes[at].name, placed[at].offset);
}

// A box dragged is saved at once. A select box selects what it touches. A box pressed
// and let go where it was stays the one selected, or with shift, one selected before the
// press leaves the selection.
void Graph::release(VP::Cook &frame, bool room) {
  _dragging = false;
  _panning = no_box;
  if (const std::optional<glm::vec2> from = std::exchange(_select_from, std::nullopt);
      from && room)
    select_touched(frame.commands(), *from);
  if (!_grab)
    return;
  const Grab grab = *std::exchange(_grab, std::nullopt);
  if (grab.moved) {
    _at_home = false; // so the boxes a person arranged stay where they see them
    save(frame);
    return;
  }
  if (grab.corner || grab.divider)
    return;
  if (!room || grab.box >= _boxes.boxes.size())
    return;
  const Box &pressed = _boxes.boxes[grab.box];
  if (grab.takes_out) {
    std::vector<std::string> chosen = _selection;
    std::erase(chosen, pressed.name);
    select(frame.commands(), chosen);
  } else if (!grab.shifted && _selection.size() > 1) {
    select(frame.commands(), std::span(&pressed.name, 1));
  }
}

// A second press on a row's name that names a file opens it, as a line typed would: a
// node's file, from its folder in the view or the library, the manifest of the recipe a
// node uses, that of a view where it is hosted from, a file's own box, or a row of what
// lies outside naming what a relation reaches, a folder showing in the graph; a box's
// name and its ports open none, nor the rest of a row past its name, which is the box's,
// as a second press there goes into a node. Whether one was opened. open shows the panel
// it hands the file to, as it does for a line typed.
bool Graph::open(VP::Cook &frame, std::size_t at) {
  const std::size_t row = row_under(at);
  const std::filesystem::path opened =
      row == title_row ? _boxes.boxes[at].opens
                       : (row < _boxes.boxes[at].rows ? rows_in(_boxes, at)[row].opens
                                                      : std::filesystem::path());
  if (opened.empty() || (row != title_row && !on_text(at, rows_in(_boxes, at)[row].text)))
    return false;
  frame.commands().send(std::format("open {}", opened.generic_string()));
  return true;
}

// Whether the pointer is on a row's text: from the box's left edge to its last letter
// and a cell past it, as wide as the row draws it at zoom 1.
bool Graph::on_text(std::size_t at, std::string_view text) const {
  const float from = on_screen(glm::vec2(_layout.placed()[at].at)).x;
  return (_pointer.x - from) / _pan_zoom.zoom <=
         static_cast<float>((name_margin + text.size() + 1) * _laid_cell.x);
}

// The row of a box under the pointer, among its rows; title_row for its name's, more_row
// for the row standing for those it lists past what shows, and one past them below
// them.
std::size_t Graph::row_under(std::size_t at) const {
  const Placed &placed = _layout.placed()[at];
  if (placed.split < static_cast<std::int32_t>(placed.extent.y) &&
      _pointer.y >= divider_of(at))
    return _boxes.boxes[at].rows; // its preview, past its rows
  const float slot = ((_pointer.y - on_screen(glm::vec2(placed.at)).y) / _pan_zoom.zoom -
                      static_cast<float>(pad)) /
                         static_cast<float>(_laid_cell.y) -
                     1.0f;
  if (slot < 0.0f)
    return title_row;
  const auto shown = static_cast<std::size_t>(slot);
  return shown < Layout::shown_rows(placed) ? Layout::row_at(placed, shown)
                                            : _boxes.boxes[at].rows;
}

// The wheel zooms by steps, about the pointer, which stays over the same place of the
// graph, and a middle drag about where it was pressed, a step each PanZoom::drag_step
// pixels it goes sideways, right nearer and left farther; the wheel's turn sideways does
// nothing yet. Zoomed in to three times as near as zoom 1, or as near as it goes, the
// graph shows the inside of the box under that place, a view's as its folder's, which
// switches to no other view, so a person looks into a project from where they are and
// switches by a press, the menu or a line; zoomed out to leave_share as near
// as home, as far as it goes here, a level up, once the level it left last shows: a turn
// goes on while the level up is read, which would take it up a level each step. Where
// the wheel and a drag on the ground took the graph is not kept, so a view shows from
// home again.
void Graph::turn(VP::Cook &frame, float steps, glm::vec2 about) {
  const float farthest = _home_zoom * leave_share;
  _pan_zoom.wheel(
      steps, about - glm::vec2(_area->offset), farthest, PanZoom::most * _drawn);
  _at_home = false;
  if (steps < 0.0f && _pan_zoom.zoom <= farthest) {
    if (_left.empty())
      leave(frame);
    return;
  }
  if (steps <= 0.0f || _pan_zoom.zoom < std::min(enter_zoom, PanZoom::most) * _drawn)
    return;
  if (const std::size_t at = hit(about); at != no_box && _boxes.boxes[at].role)
    enter(frame, at, false);
}

// A box's inside, as a second press or the wheel goes into it: a view's, as view switch,
// a node's, empty or not, as the inside param, which a line sets as a press does (V06),
// and a folder's, as the relations part's folder param, or, for a folder a view vulpen
// hosts is, that view; and from the name of what lies outside, which has no role, a
// level up. Where it switches not, a view's is its folder's, and a folder another view
// is shows as a folder. False for a box with no inside.
template <class Port> bool Graph::enter(Port &port, std::size_t at, bool switches) {
  _showing.clear(); // another level, where the box asked for stays out of focus
  const Box &entered = _boxes.boxes[at];
  if (!entered.role) {
    if (row_under(at) != title_row)
      return false;
    leave(port);
    _left.clear(); // from home, as , goes up
    return true;
  }
  _left.clear(); // a level gone into starts at home
  if (entered.view && switches) {
    port.commands().send(std::format("view switch {}", entered.name));
  } else if (entered.view) {
    const VP::View *const view = port.view(entered.name);
    if (!view || view->file.empty())
      return false;
    show_folder(port.commands(), view->file.parent_path());
  } else if (entered.has_inside && !_relations->folder.empty())
    into_folder(port, folder_of(at), switches);
  else if (entered.has_inside)
    port.commands().send(
        std::format("{}: param set {} inside {}", _view, _name, entered.name));
  return entered.view || entered.has_inside;
}

// A folder shown, or, for a folder a view vulpen hosts is, that view, where it switches;
// the frame and a command both get here, as a press and cd do. The view shown is there
// already unless a folder shows in its place, or a node's inside, whose params are unset
// only while set, as the engine refuses to unset one that is not.
template <class Port>
void Graph::into_folder(Port &port, const std::filesystem::path &folder, bool switches) {
  if (const std::optional<std::string> view = view_in(port, folder);
      !view || (!switches && *view != _shown))
    show_folder(port.commands(), folder);
  else if (*view != _shown)
    port.commands().send(view->empty() ? std::string("view switch")
                                       : std::format("view switch {}", *view));
  else if (!_relations->asked.empty())
    show_view(port.commands());
  else if (!_inside.empty())
    port.commands().send(std::format("{}: param unset {} inside", _view, _name));
}

// Out of the node whose inside shows, to the inside of the node holding it, or the top;
// out of a view's top to the view hosting it, as view switch shows it, and out of the top
// of the start view to the folder holding its folder, where its folder is a
// box; out of a folder to the one holding it, up to the top of its repository. The level
// shown next shows the box left in focus, unless the caller lets go of it. Once a line
// left a node's inside, the boxes show it still until the next frame builds them, so a
// wheel turning on leaves it once, as its inside param, which it keeps as the line set
// it, differs from the inside they show. The top is the one the last reading found, which
// comes frames after the folder asked: a press before it, as , pressed fast, finds none
// yet or another repository's, and goes no further up, so it never leaves the repository.
template <class Port> void Graph::leave(Port &port) {
  _showing.clear();
  if (!_built_flat)
    return;
  if (const std::filesystem::path folder(_relations->asked); !folder.empty()) {
    const std::filesystem::path below =
        folder.lexically_relative(std::filesystem::path(_relations->top));
    if (!_relations->top.empty() && !below.empty() && below != "." &&
        *below.begin() != "..") {
      _left = folder.lexically_normal().generic_string();
      show_folder(port.commands(), folder.parent_path());
    }
    return;
  }
  if (_boxes.scope.empty()) {
    const VP::View *const view = port.view(_shown);
    if (const std::optional<std::string> host = host_of(port, _shown)) {
      _left = _shown;
      port.commands().send(host->empty() ? std::string("view switch")
                                         : std::format("view switch {}", *host));
    } else if (view && !view->file.empty()) {
      _left = view->file.parent_path().lexically_normal().generic_string();
      show_folder(port.commands(), view->file.parent_path().parent_path());
    }
    return;
  }
  if (_inside != _boxes.scope)
    return;
  _left = _boxes.scope;
  const std::size_t holder = parent_of(_built_flat->nodes, _left);
  _inside = holder == no_box ? std::string() : _built_flat->nodes[holder].name;
  port.commands().send(
      _inside.empty() ? std::format("{}: param unset {} inside", _view, _name)
                      : std::format("{}: param set {} inside {}", _view, _name, _inside));
}

bool Graph::selected(std::string_view node) const {
  return _selected_in == _shown &&
         std::ranges::find(_selection, node) != _selection.end();
}

// As a line, so a press selects as a script or an agent does (V06); a box no line can
// name, as what lies outside, joins the selection after it, raised as select raises the
// others, for the eye alone, as no line reaches it.
void Graph::select(VP::CommandPort &commands, std::span<const std::string> nodes) {
  std::string line = std::format("{}: select", _shown);
  for (const std::string &node : nodes)
    if (nameable(node))
      line.append(" ").append(node);
  commands.send(line);
  for (const std::string &node : nodes)
    if (!nameable(node) && _selected_in == _shown) {
      raise(node);
      _selection.push_back(node);
    }
}

// Each box the select box touches joins the selection, and each selected already leaves
// it, as shift with a press adds one or takes it out; the select box is cut at the area,
// as it shows, so only what shows of a box is touched, and of a frame its rows.
void Graph::select_touched(VP::CommandPort &commands, glm::vec2 from) {
  std::vector<std::string> chosen;
  if (_selected_in == _shown)
    chosen = _selection;
  const VP_VIEW::Rect swept = select_box(from);
  bool touched_any = false;
  for (std::size_t at = 0; at < _layout.placed().size(); ++at) {
    const Box &touched = _boxes.boxes[at];
    if (!touches(solid(at), swept))
      continue;
    touched_any = true;
    if (selected(touched.name))
      std::erase(chosen, touched.name);
    else
      chosen.push_back(touched.name);
  }
  if (touched_any)
    select(commands, chosen);
}

// From the box after the one selected last, or the first, round to that one: the first
// whose name or a row holds the words is selected, as select does, so the next find goes
// on past it; the graph stays where it is, as the find bar's search only marks a box.
void Graph::find(VP::Call &call) {
  std::string wanted;
  for (const std::string_view word : call.arguments())
    wanted.append(wanted.empty() ? "" : " ").append(word);
  const std::vector<Box> &boxes = _boxes.boxes;
  std::size_t start = 0;
  if (_selected_in == _shown)
    for (const std::string &name : _selection)
      if (const auto at = std::ranges::find(boxes, name, &Box::name); at != boxes.end())
        start = static_cast<std::size_t>(at - boxes.begin()) + 1;
  for (std::size_t step = 0; step < boxes.size(); ++step) {
    const std::size_t at = (start + step) % boxes.size();
    const std::span<const BoxRow> rows = rows_in(_boxes, at);
    if (mentions(boxes[at].title, wanted) ||
        std::ranges::any_of(rows, [&](const BoxRow &row) {
          return mentions(row.text, wanted) || mentions(row.written, wanted);
        })) {
      select(call.commands(), std::span(&boxes[at].name, 1));
      call.reply(std::format("found {} in {}", wanted, boxes[at].name));
      return;
    }
  }
  call.reply(std::format("no box the graph shows holds {}", wanted));
}

// One cd, acting on whoever sent it: a line a person sent from the field of a terminal of
// this graph, which holds the keys and took the enter that sent it this frame, as the
// line runs as it is sent, and the lines it sends on its way, as ls asking where, moves
// that terminal's folder alone (cd_terminal); any other, as a press on a box, its menu or
// a word of the tab, a script's line or an ai's, moves the graph. With none,
// where the graph is, from where vulpen started, as a prompt shows a folder, or / at
// the top of the view vulpen started with, which shows no folder, as cd / goes there, so
// ls tells that top from the folder vulpen started in. Else the graph's panel shows, as
// for graph show, as open hands a folder here, once the place is known, so a line refused
// moves nothing: .. up a level, as , goes, from home; / the top of the view shown, or of
// the repository a folder shown is in; a word, a box of the level shown by its name, or
// in a folder shown a folder in it; a path, by either separator the system knows, from
// where it was typed, a folder, or the view whose folder it is, as a second press on its
// box goes there. Any other place is refused, naming why.
void Graph::cd(VP::Call &call) {
  const auto sent = [](const VP::Event &event) {
    return event.kind == VP::Event::Kind::key && event.down && event.name == "enter";
  };
  if (const auto typed = std::ranges::find(_prompts, _typed->focus);
      typed != _prompts.end() && std::ranges::any_of(_typed->to(*typed), sent))
    return cd_terminal(call, *typed);
  if (call.arguments().empty()) {
    call.reply(_place->folder.empty()
                   ? std::string("/")
                   : std::filesystem::path(_place->folder)
                         .lexically_proximate(std::filesystem::current_path())
                         .generic_string());
    return;
  }
  // Another level, where the box graph show asked for stays out of focus.
  const auto go = [&] {
    show_panel(call.commands(), _view, _name);
    _showing.clear();
  };
  const auto goes_in = [](const Box &box) { return box.view || box.has_inside; };
  const std::string_view to = call.arguments().front();
  const std::string &folder = _relations->asked;
  // A folder shown at the top goes no further up, so the line says why, and where else.
  if (const std::filesystem::path top(_relations->top);
      to == ".." && !folder.empty() && !top.empty() &&
      std::filesystem::path(folder).lexically_relative(top).lexically_normal() == ".") {
    show_panel(call.commands(), _view, _name);
    call.reply(std::format(
        "{} is as far up as cd .. goes: its repository's top, or "
        "outside one the first folder gone into; cd <path> goes "
        "anywhere",
        top.lexically_proximate(std::filesystem::current_path()).generic_string()));
  } else if (to == "..") {
    go();
    leave(call);
    _left.clear();
    call.reply("went up a level");
  } else if (to == "/" && !folder.empty()) {
    go();
    into_folder(call, _relations->top);
    call.reply(std::format("went to {}, its repository's top",
                           std::filesystem::path(_relations->top)
                               .lexically_proximate(std::filesystem::current_path())
                               .generic_string()));
  } else if (to == "/") {
    go();
    if (!_inside.empty())
      call.commands().send(std::format("{}: param unset {} inside", _view, _name));
    call.reply("went to the view's top");
  } else if (const bool typed = std::filesystem::path(to).has_parent_path();
             typed || !folder.empty()) {
    std::filesystem::path path =
        (typed ? std::filesystem::path(to) : std::filesystem::path(folder) / to)
            .lexically_normal();
    if (path.filename().empty())
      path = path.parent_path();
    // A node's folder is the node (RV08): into it, its ports and wires shown, as cd
    // <name> goes, while the view shows.
    if (folder.empty() && call.view(_shown) == &call.view())
      for (const VP::Node &node : call.unfolded().nodes)
        if (!node.folder.empty() && node.folder.lexically_normal() == path) {
          const auto box = std::ranges::find(_boxes.boxes, node.name, &Box::name);
          if (box != _boxes.boxes.end() && !goes_in(*box))
            throw std::runtime_error(std::format("{} holds nothing to go into", to));
          go();
          if (box == _boxes.boxes.end())
            call.commands().send(
                std::format("{}: param set {} inside {}", _view, _name, node.name));
          else
            enter(call, static_cast<std::size_t>(box - _boxes.boxes.begin()));
          call.reply(std::format("went into {}", node.name));
          return;
        }
    must_be_folder(call.files(), path);
    go();
    into_folder(call, path);
    call.reply(std::format("went to {}", said_path(path)));
  } else {
    const auto named = std::ranges::find_if(_boxes.boxes, [&](const Box &box) {
      return box.role && (box.name == to || box.title == to);
    });
    if (named == _boxes.boxes.end())
      throw std::runtime_error(
          std::format("no box the graph shows is named {}; ls lists what is here", to));
    if (!goes_in(*named))
      throw std::runtime_error(std::format("{} holds nothing to go into", to));
    go();
    enter(call, static_cast<std::size_t>(named - _boxes.boxes.begin()));
    call.reply(std::format("went into {}", to));
  }
}

// A terminal's own folder, as a shell's cd moves one: its folder param, which its prompt
// shows and the lines typed in it count from, the graph and its panel staying where they
// are. With none, where it is, from where vulpen started, / at the top of the view vulpen
// started with, as the graph's cd answers, so ls lists it; / lets go of the param, the
// prompt showing the folder of the view lines go to again, as it does from the start;
// .., a name or a path, from its folder, by either separator the system knows, a folder
// or refused, naming why.
void Graph::cd_terminal(VP::Call &call, std::string_view terminal) {
  const VP::View *const own = call.view(_view);
  const std::string_view kept = own ? held_param(*own, terminal, prompt_param) : "";
  const std::string_view current = call.commands().current();
  const auto view_of = [&](std::string_view name) { return call.view(name); };
  const std::filesystem::path here = prompt_folder(kept, current, view_of);
  if (call.arguments().empty())
    return call.reply(here.empty() ? std::string("/") : said_path(here));
  const std::string_view to = call.arguments().front();
  if (to == "/") {
    if (!kept.empty())
      call.commands().send(
          std::format("{}: param unset {} {}", _view, terminal, prompt_param));
    const std::filesystem::path top = prompt_folder({}, current, view_of);
    return call.reply(top.empty()
                          ? std::string("went to the view's top")
                          : std::format("went to {}, the view's", said_path(top)));
  }
  const std::filesystem::path from =
      here.empty() ? std::filesystem::current_path() : here;
  std::filesystem::path path = (from / to).lexically_normal();
  if (path.filename().empty())
    path = path.parent_path();
  must_be_folder(call.files(), path);
  call.commands().send(std::format("{}: param set {} {} {}",
                                   _view,
                                   terminal,
                                   prompt_param,
                                   VP::quoted(path.generic_string())));
  call.reply(std::format("went to {}", said_path(path)));
}

// The folder holding a file or a folder, by its path, as cd goes to a folder, and there
// the box showing it, selected and in focus once the level is laid out, as a press on a
// box selects it; and the graph's panel, as a person asking for a box looks at it. The
// level the graph shows already is homed again, so the box shows there too. A path that
// names nothing is refused (A02).
void Graph::show_path(VP::Call &call) {
  std::filesystem::path path(call.resolved(call.arguments().front()));
  if (path.filename().empty())
    path = path.parent_path();
  const std::filesystem::path holding = path.parent_path();
  const std::vector<std::string> names = call.files().list(holding.string());
  const std::string name = path.filename().string();
  if (std::ranges::find(names, name) == names.end() &&
      std::ranges::find(names, name + '/') == names.end())
    throw std::runtime_error(std::format("{} is no file or folder", typed_path(path)));
  show_panel(call.commands(), _view, _name);
  const bool there = at_level(call, holding);
  if (!there)
    into_folder(call, holding);
  _left.clear();
  _showing = path.generic_string();
  _showing_selected = false;
  _at_home = true;
  _homing = _homing || there;
  call.reply(std::format("showed {} in the {}", typed_path(path), _kind));
}

// Whether the boxes shown are a folder's level, as into_folder goes to it: the folder's
// own, once read, or the top of the view whose folder it is.
bool Graph::at_level(VP::Call &call, const std::filesystem::path &folder) const {
  if (const std::optional<std::string> view = view_in(call, folder))
    return *view == _shown && _relations->asked.empty() && _inside.empty();
  return !_built_folder.empty() && _built_folder == _relations->asked &&
         same_place(_relations->asked, folder);
}

// The folder of what shows, as it changes: the folder asked, as soon as a line asks it,
// as ls lists it, not once it is read, which takes seconds for a repository; or the
// folder of the node whose inside shows, which holds its files and the nodes inside it
// (RV08), or of the view; none at the top of the start view, which shows no folder, as
// cd answers / there.
void Graph::place(const VP::View *edited, const VP::View *flat) {
  _placed = _relations->asked;
  std::filesystem::path folder(_relations->asked);
  if (folder.empty() && edited && flat) {
    const auto scope = std::ranges::find(flat->nodes, _boxes.scope, &VP::Node::name);
    const bool top = _boxes.scope.empty() || scope == flat->nodes.end();
    folder = !top             ? scope->folder
             : _shown.empty() ? std::filesystem::path()
                              : edited->file.parent_path();
  }
  if (_place->folder != folder.string()) {
    _place->folder = folder.string();
    _tab_named = false; // its words count from the place
  }
}

// The boxes shown leave the .ini, where they were put and the sizes they were given, so
// the graph lays them out alone again and shows them from home; the boxes of the other
// levels the .ini keeps stay. Saved at once, and taken back by control with z, as a drag.
void Graph::arrange_anew(VP::FilePort &files) {
  remember();
  for (const Box &box : _boxes.boxes) {
    _arranged.places.erase(box.name);
    _arranged.sizes.erase(box.name);
    _arranged.previews.erase(box.name);
  }
  _laid = false;
  _homing = true;
  keep(files);
}

// Each box selected goes as a right press on it offers: remove, or for a view it hosts
// view close, pressed in the menus for every box of a kind at once, which hand each line
// to the terminal's type, so it shows the line and its answer and undo takes it back, as
// the menu's own press (V06); a node with files in its folder is refused, naming remove
// force. Views the delete before asked to close and that are still there, as view close
// refused them over what no view save kept, go as view close force, so a second press
// closes them anyway, while nothing was saved or changed since, which undo counts; else
// it asks again. A node inside another selected goes with that one, and what no
// menu removes, as what lies outside and the view's own manifest, stays.
void Graph::erase(VP::Cook &frame, bool force) {
  std::vector<std::pair<std::string, std::vector<std::string>>> kinds; // names, by kind
  for (const std::string &name : _selection) {
    const auto box = std::ranges::find(_boxes.boxes, name, &Box::name);
    if (box == _boxes.boxes.end() ||
        std::ranges::any_of(_selection, [&](const std::string &other) {
          return name != other && VP::within(name, other);
        }))
      continue;
    const auto [kind, named] =
        menu_of(frame, static_cast<std::size_t>(box - _boxes.boxes.begin()), false);
    if (kind.empty() || background(kind) || kind == "manifest" || !nameable(named))
      continue;
    auto found = std::ranges::find(
        kinds, kind, &std::pair<std::string, std::vector<std::string>>::first);
    if (found == kinds.end())
      found = kinds.insert(kinds.end(), {kind, {}});
    found->second.push_back(named);
  }
  std::vector<std::string> closing;
  for (const auto &[kind, names] : kinds) {
    if (kind == "view")
      closing = names;
    const bool again =
        kind == "view" && names == _closing && frame.commands().done() == _closing_done;
    std::string line =
        std::format("menu press {} {} for",
                    kind,
                    kind == "view"            ? again ? "view close force" : "view close"
                    : force && kind != "file" ? "remove force"
                                              : "remove");
    for (const std::string &name : names)
      line.append(" ").append(name);
    frame.commands().send(line);
  }
  _closing = std::move(closing);
  _closing_done = frame.commands().done();
  _grab.reset();
}

// A save the disk refuses is named in the log, and the graph goes on.
void Graph::save(VP::Cook &frame) {
  try {
    keep(frame.files());
  } catch (const std::runtime_error &failure) {
    frame.log(VP::Level::error, failure.what());
  }
}

// Whole, through the file port, which writes a temp file and renames it over the old
// one (RA04). Throws naming a save the disk refuses.
void Graph::keep(VP::FilePort &files) {
  if (_ini.empty() || _refused)
    return;
  files.save(_ini, text_of(_arranged));
  _saved = true;
}

const std::string &Graph::ini() const {
  return _ini;
}

bool Graph::saved() {
  return std::exchange(_saved, false);
}

// What another graph saved of the file this one shows, laid out anew. Its own steps on
// the file go, since taking one back would take back what the other graph moved too.
void Graph::take(std::string_view text) {
  try {
    _arranged = arranged_of(text);
  } catch (const std::runtime_error &) {
    return; // a mistake the graph that saved it refused too
  }
  _histories.erase(_ini);
  _laid = false;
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

// A rename of the frame before, of a node's folder or of a file in one, renames its box
// and the boxes inside it (RV08), so where a person put them stays theirs, and the file
// keeps that: a node by its name, a file as node/file, the view's own as /file.
void Graph::follow(VP::FilePort &files) {
  if (_ini.empty() || _refused || files.moved().empty())
    return;
  const std::filesystem::path top =
      std::filesystem::path(_ini).parent_path().parent_path();
  const auto key = [](const std::filesystem::path &path, bool file) {
    std::string name;
    for (const std::filesystem::path &part : file ? path.parent_path() : path)
      name.append(name.empty() ? "" : ".").append(part.string());
    return file ? std::format("{}/{}", name, path.filename().string()) : name;
  };
  bool any = false;
  for (const VP::Moved &moved : files.moved()) {
    const std::filesystem::path from =
        std::filesystem::path(moved.from).lexically_relative(top);
    const std::filesystem::path to =
        std::filesystem::path(moved.to).lexically_relative(top);
    if (moved.to.empty() || from.empty() || to.empty() || *from.begin() == ".." ||
        *to.begin() == "..")
      continue;
    for (const bool file : {false, true})
      any = renamed(_arranged, key(from, file), key(to, file)) || any;
  }
  if (any)
    keep(files);
}

// The previews param as bind reads it, and the node each entry is of, which each box
// asks every frame; a change lays the boxes out again, as a box showing a preview, or no
// longer, grows or shrinks for it, and how an image no longer asked for looked goes, so
// one asked for again fills its box whole.
void Graph::set_previewed(std::vector<std::string> previewed) {
  if (previewed == _previewed)
    return;
  _laid = false;
  _previewed = std::move(previewed);
  _previewed_nodes.clear();
  for (const std::string &entry : _previewed)
    _previewed_nodes.push_back(entry_node(entry));
  std::erase_if(_looks, [&](const auto &kept) {
    return std::ranges::find(_previewed, kept.first) == _previewed.end();
  });
}

// A move of the frame before in the folder of the view shown, of a node's folder or of a
// file, as rename and remove make, carries what the boxes show, as follow carries where
// they are: an entry of a file in it names it where it went, an image of a node in it is
// the moved node's, as is interact's node, and how an image looked stays with it. One
// deleted, or moved out of the view's folder, goes, so nothing reads a file that is no
// more, nor keeps a pane for it. The lines keep that, and each move is read twice, the
// second finding the entries moved already.
void Graph::follow_previews(VP::Cook &frame) {
  const VP::View *const view = frame.view(_shown);
  if (frame.files().moved().empty() || !view || view->file.empty() ||
      (_previewed.empty() && _interact.empty()))
    return;
  const std::filesystem::path top =
      std::filesystem::absolute(view->file.parent_path()).lexically_normal();
  // A path from the view's folder as a move leaves it: where it went, the same where the
  // move was of none of it, and empty where it went out of the folder or was deleted.
  const auto carried = [&](const VP::Moved &moved, const std::filesystem::path &path) {
    const std::filesystem::path from =
        std::filesystem::path(moved.from).lexically_normal().lexically_relative(top);
    if (from.empty() || from == "." || *from.begin() == "..")
      return path;
    const auto [left, rest] = std::ranges::mismatch(from, path);
    if (left != from.end())
      return path;
    const std::filesystem::path to =
        moved.to.empty()
            ? std::filesystem::path()
            : std::filesystem::path(moved.to).lexically_normal().lexically_relative(top);
    if (to.empty() || to == "." || *to.begin() == "..")
      return std::filesystem::path();
    std::filesystem::path went = to;
    for (auto part = rest; part != path.end(); ++part)
      went /= *part;
    return went;
  };
  // A node by its folder's path, dotted (RV08).
  const auto dotted = [](const std::filesystem::path &folder) {
    std::string name;
    for (const std::filesystem::path &part : folder)
      name.append(name.empty() ? "" : ".").append(part.string());
    return name;
  };
  // A node's name as it is after the moves, or empty, gone; the top node stays.
  const auto node_after = [&](std::string_view node) {
    if (node == VP::top_node)
      return std::string(node);
    std::filesystem::path folder = VP::path_of(node);
    for (const VP::Moved &moved : frame.files().moved())
      if (!folder.empty())
        folder = carried(moved, folder);
    return dotted(folder);
  };
  std::vector<std::string> previewed;
  for (const std::string &entry : _previewed) {
    std::string after;
    if (entry.find('/') == std::string::npos) {
      const std::string_view node = VP::port_node(entry);
      if (const std::string moved = node_after(node); !moved.empty())
        after = std::format("{}{}", moved, std::string_view(entry).substr(node.size()));
    } else {
      const auto [file, range] = file_entry(entry);
      std::filesystem::path path = std::filesystem::path(file).lexically_normal();
      for (const VP::Moved &moved : frame.files().moved())
        if (!path.empty())
          path = carried(moved, path);
      if (!path.empty())
        after = range ? std::format("{}{}{}", entry_path(path), range_mark, *range)
                      : entry_path(path);
    }
    if (after != entry)
      if (auto look = _looks.extract(entry); look && !after.empty()) {
        look.key() = after;
        _looks.insert(std::move(look));
      }
    if (!after.empty())
      previewed.push_back(std::move(after));
  }
  if (const std::string interact = _interact.empty() ? _interact : node_after(_interact);
      interact != _interact) {
    frame.commands().send(
        interact.empty()
            ? std::format("{}: param unset {} {}", _view, _name, interact_param)
            : std::format(
                  "{}: param set {} {} {}", _view, _name, interact_param, interact));
    _interact = interact;
  }
  if (previewed != _previewed) {
    send_previews(frame.commands(), previewed);
    set_previewed(std::move(previewed));
  }
}

// The ground under the whole area, in the role of its lines, which the graph's shaders
// draw before the parts that draw the rest; then each box in the order drawn, so the box
// drawn last shows over the others.
void Graph::write(VP::Cook &frame, glm::uvec2 cell) {
  const std::span<VP_VIEW::Rect> ground = frame.write(_ground);
  ground.front() = {
      .offset = _area->offset, .extent = _area->extent, .role = VP_VIEW::role("border")};
  frame.write(_ground, ground_room);
  const std::span<VP_VIEW::Rect> rects = frame.write(_rects);
  std::uint32_t written = 0;
  for (const std::size_t at : _order)
    write_box(rects, written, at);
  write_corners(rects, written);
  if (_select_from)
    write_select_box(rects, written);
  frame.write(_rects, written); // the used length, which rects draws
  _covers.clear();
  for (const std::size_t at : _order)
    _covers.push_back(cut(solid(at), *_area));
  write_previews(frame);
  write_labels(frame, cell);
  write_curves(frame);
}

// The images the view shown makes, which graph pin and preview take, named
// anew as its ports change, as a rebuild hands new ones.
void Graph::follow_made(VP::Cook &frame) {
  const std::span<const VP::NodePort> ports =
      _relations->folder.empty() ? frame.ports(_shown) : std::span<const VP::NodePort>();
  if (ports.data() == _made_from)
    return;
  _made_from = ports.data();
  _laid = false; // a box showing an image that went, or came, shrinks or grows
  _made.clear();
  for (const VP::NodePort &port : ports)
    if (port.kind == "image" && port.writes)
      _made.push_back(std::format("{}.{}", port.node, port.name));
}

// Under a node's box's rows, past the divider, the image of the node graph preview asked
// for, as Cook::preview hands it from the frame after the graph first asks, whole:
// so a box shows what its node makes. It fills the part under the divider, cut at its
// edges, as near and moved as control with the wheel and a drag left it. None for a
// box holding boxes, whose inside shows them, and a node of the view the graph runs in,
// whose images its own connections sample; none until asked, as each costs a pass a
// frame. A lone .vert or .frag asked for with no range is drawn alone, at the box's size,
// and asked for only while its box shows, as each draws an image of its own. The previews
// part draws every image after every box, so each is cut, as its box's text is, under the
// boxes drawn after its box, in pieces.
void Graph::write_previews(VP::Cook &frame) {
  const std::span<VP_VIEW::Preview> previews = frame.write(_previews);
  std::uint32_t written = 0;
  for (std::size_t drawn = 0; drawn < _order.size(); ++drawn) {
    const std::size_t at = _order[drawn];
    const std::string *const asked = shown_in(at);
    const Placed &placed = _layout.placed()[at];
    if (!asked || placed.frames || written == previews.size())
      continue;
    const VP_VIEW::Rect room = preview_of(at);
    const VP_VIEW::Rect shows = cut(room, *_area);
    const bool visible = shows.extent.x != 0 && shows.extent.y != 0;
    std::optional<std::uint32_t> image;
    if (!drawn_alone(*asked))
      image = frame.preview(_shown, *asked);
    else if (visible && _laid_cell.x != 0) {
      const auto cells = static_cast<std::int32_t>(placed.extent.x / _laid_cell.x);
      image = alone_image(frame,
                          *asked,
                          room,
                          static_cast<std::size_t>(std::max(cells - 2 * name_margin, 1)));
    }
    const auto look = _looks.find(*asked);
    const Look seen = look == _looks.end() ? Look{} : look->second;
    if (!image || *image == 0 || !visible)
      continue;
    _over.clear();
    for (const VP_VIEW::Rect &cover : std::span(_covers).subspan(drawn + 1))
      if (touches(cover, shows))
        _over.push_back(cover);
    const Pieces pieces = uncovered(shows, _over);
    for (const VP_VIEW::Rect &piece : std::span(pieces.rects).first(pieces.count))
      if (written < previews.size())
        previews[written++] = {.offset = room.offset,
                               .extent = room.extent,
                               .image = *image,
                               .clear = 0.0f,
                               .from = seen.from,
                               .to = seen.from + 1.0f / seen.zoom,
                               .shown = piece.offset,
                               .shown_extent = piece.extent,
                               .fills = 1};
  }
  frame.write(_previews, written);
}

// What a box shows under its rows, one entry of previews a box: the first that names its
// node or a node inside it, an image while a node makes it, or a file, so a box holding
// two nodes asked for at their own level shows one of them; none for none, a view's box,
// or while a folder shows, whose boxes are named from it, not from the view the entries
// are of. It allocates nothing, as each box asks every frame.
const std::string *Graph::entry_in(std::size_t at) const {
  const Box &box = _boxes.boxes[at];
  if (box.view || !_built_folder.empty())
    return nullptr;
  for (std::size_t each = 0; each < _previewed.size(); ++each) {
    const std::string &entry = _previewed[each];
    if (VP::within(_previewed_nodes[each], box.name) &&
        (entry.find('/') != std::string::npos ||
         std::ranges::find(_made, entry) != _made.end()))
      return &entry;
  }
  return nullptr;
}

// The image a box shows behind its rows, of what entry_in finds: an image, or a lone
// stage it draws alone; none for none, or a file whose rows it shows.
const std::string *Graph::shown_in(std::size_t at) const {
  const std::string *const entry = entry_in(at);
  return entry && (entry->find('/') == std::string::npos || drawn_alone(*entry))
             ? entry
             : nullptr;
}

// The rows of each file previews names, read once it is asked and again once it changed
// on disk, as the editor colours them, but a lone stage drawn alone; those it no longer
// names go, as does why one drawn alone drew nothing. Read, its box is laid out anew for
// as many rows as it has. The file is opened as the graph cooks, as only then the view
// it shows names its folder, so the file port watches it, and an edit that builds
// nothing shows too. One that cannot be read shows none, its cause logged once, not at
// each read again (RC04).
void Graph::follow_code(VP::Cook &frame) {
  std::erase_if(_code, [&](const auto &kept) {
    return std::ranges::find(_previewed, kept.first) == _previewed.end();
  });
  std::erase_if(_unread, [&](const std::string &kept) {
    return std::ranges::find(_previewed, kept) == _previewed.end();
  });
  std::erase_if(_alone_refused, [&](const auto &kept) {
    return std::ranges::find(_previewed, kept.first) == _previewed.end() ||
           !drawn_alone(kept.first);
  });
  for (const std::string &entry : _previewed) {
    if (entry.find('/') == std::string::npos || drawn_alone(entry))
      continue;
    const auto [file, rows] = file_entry(entry);
    try {
      const VP::View *const view = frame.view(_shown);
      if (!view)
        throw std::runtime_error(std::format("{}: no view shows to read it from", file));
      const std::filesystem::path path =
          (std::filesystem::absolute(view->file.parent_path()) / file).lexically_normal();
      const VP::File opened = frame.file(path.string());
      const std::uint64_t version = frame.files().version(opened);
      if (const auto kept = _code.find(entry); kept != _code.end() &&
                                               kept->second.file.index == opened.index &&
                                               kept->second.version == version)
        continue;
      Previewed &code = _code[entry];
      code = {.file = opened, .version = version};
      _laid = false;
      const std::string_view text = frame.files().text(opened);
      const std::vector<std::string> names =
          text.empty() ? frame.files().list(path.parent_path().string())
                       : std::vector<std::string>{};
      if (text.empty() &&
          std::ranges::find(names, path.filename().string()) == names.end())
        throw std::runtime_error(std::format("{}: cannot be read", path.string()));
      code.rows =
          code_rows(text, file, rows ? std::optional(range_of(*rows)) : std::nullopt);
      _unread.erase(entry);
    } catch (const std::runtime_error &failure) {
      if (_unread.insert(entry).second)
        frame.log(VP::Level::error, failure.what());
    }
  }
}

// The rows a box shows behind its own, of what entry_in finds: a file's, or for a lone
// stage drawn alone, why it drew nothing, in the image's place; none for none, an image,
// or a box holding boxes.
const std::vector<CodeRow> *Graph::code_in(std::size_t at) const {
  const std::string *const entry = entry_in(at);
  if (!entry || entry->find('/') == std::string::npos || _layout.placed()[at].frames)
    return nullptr;
  if (drawn_alone(*entry)) {
    const auto refused = _alone_refused.find(*entry);
    return refused == _alone_refused.end() ? nullptr : &refused->second.rows;
  }
  const auto code = _code.find(*entry);
  return code == _code.end() ? nullptr : &code->second.rows;
}

// Whether a previews entry is a lone .vert or .frag given no range, which its box draws
// alone, the stage it lacks lent by the node the stand_ins param names; with none, its
// rows show, as any file's.
bool Graph::drawn_alone(std::string_view entry) const {
  if (_stand_ins.empty() || entry.find('/') == std::string_view::npos)
    return false;
  const auto [file, rows] = file_entry(entry);
  return !rows && std::ranges::find(_lone, file) != _lone.end();
}

// The image a lone stage draws alone into, at its box's size, scaled down whole while
// that is more than the window, which the engine draws after its view's work: none while
// it waits, and none while refused, its cause then the rows its box shows instead, said
// once (A02).
std::optional<std::uint32_t> Graph::alone_image(VP::Cook &frame,
                                                const std::string &entry,
                                                const VP_VIEW::Rect &room,
                                                std::size_t columns) {
  const glm::vec2 window(frame.resolution());
  const glm::vec2 extent(room.extent);
  const float scale =
      window.x == 0.0f || window.y == 0.0f || extent.x == 0.0f || extent.y == 0.0f
          ? 0.0f
          : std::min({1.0f, window.x / extent.x, window.y / extent.y});
  const VP::Alone alone = frame.preview_alone(_shown,
                                              node_of_file(file_entry(entry).first),
                                              glm::uvec2(glm::floor(extent * scale)),
                                              _stand_ins);
  const auto kept = _alone_refused.find(entry);
  if (alone.refused.empty()) {
    if (kept != _alone_refused.end())
      _alone_refused.erase(kept);
    return alone.image;
  }
  if (kept == _alone_refused.end() || kept->second.why != alone.refused) {
    frame.log(VP::Level::warn, std::format("{}: {}", entry, alone.refused));
    _alone_refused.insert_or_assign(
        entry,
        Refusal{.why = std::string(alone.refused),
                .columns = columns,
                .rows = refusal_rows(alone.refused, columns)});
  } else if (kept->second.columns != columns) {
    kept->second.columns = columns;
    kept->second.rows = refusal_rows(alone.refused, columns);
  }
  return std::nullopt;
}

// The box of the level shown that shows a node, as its own or one inside it; none for
// none, as for a node of another level, or while a folder shows, whose boxes are its own
// folders' and files'.
std::size_t Graph::box_holding(std::string_view node) const {
  for (std::size_t at = 0; _built_folder.empty() && at < _boxes.boxes.size(); ++at)
    if (!_boxes.boxes[at].view && VP::within(node, _boxes.boxes[at].name))
      return at;
  return no_box;
}

// The interact toggle at the right end of the band of a box's name, square, centered in
// the band: on a box showing an image; none on any other, or one too far out to press.
std::optional<VP_VIEW::Rect> Graph::toggle_of(std::size_t at) const {
  if (at >= _boxes.boxes.size() || _layout.placed()[at].frames || !shown_in(at))
    return std::nullopt;
  const Placed &placed = _layout.placed()[at];
  const float width =
      static_cast<float>(selected(_boxes.boxes[at].name) ? selected_width : border_width);
  const glm::vec2 from = on_screen(glm::vec2(placed.at));
  const float right = on_screen(glm::vec2(placed.at + glm::ivec2(placed.extent))).x;
  const float band =
      static_cast<float>(pad + static_cast<std::int32_t>(_laid_cell.y)) * _pan_zoom.zoom;
  const float side = std::round(band * toggle_size);
  if (side < toggle_least)
    return std::nullopt;
  const glm::vec2 high(right - width - (band - side) / 2.0f,
                       from.y + (band + side) / 2.0f);
  return between(high - side, high, VP_VIEW::role("accent"));
}

// The box whose interact toggle is at a point, of the box drawn over the others there;
// none for none.
std::size_t Graph::toggle_under(glm::vec2 point) const {
  const std::size_t at = under(point).box;
  const std::optional<VP_VIEW::Rect> toggle = toggle_of(at);
  return toggle && VP_VIEW::contains(*toggle, point) ? at : no_box;
}

// Whether a point is on the image of the box whose node interact names, while it shows
// one, where the graph leaves the pointer to its project; never with control, which pans
// and zooms the image.
bool Graph::on_interacting(glm::vec2 point) const {
  if (_interact.empty() || _control)
    return false;
  const std::size_t at = image_under(point);
  return at != no_box && _boxes.boxes[at].name == _interact;
}

// While a box's image takes the pointer, over it or in a drag begun on it, its project
// reads the pointer as over its own window where the whole image would show, as the
// output panel's interact hands its picture's: so its camera turns as a ball under a
// drag, and comes nearer under the wheel. Only while the graph has the focus, so its
// first press only gives it that, and a menu open over the image keeps its own.
void Graph::hand(VP::Cook &frame) {
  if (_typed->focus != _name)
    return;
  const auto named = std::ranges::find(_boxes.boxes, _interact, &Box::name);
  const std::size_t at = _handing ? static_cast<std::size_t>(named - _boxes.boxes.begin())
                         : on_interacting(_pointer) ? image_under(_pointer)
                                                    : no_box;
  if (at >= _boxes.boxes.size() || !shown_in(at))
    return;
  // The whole image, as Previews.vert fills the box with it at its aspect, then nears
  // and moves it as its look says, for an image of the window's size; a lone stage drawn
  // alone draws at the box's aspect, so it fills the box.
  const VP_VIEW::Rect room = preview_of(at);
  const glm::vec2 whole = glm::max(glm::vec2(room.extent), glm::vec2(1.0f));
  const glm::vec2 pixels = glm::max(glm::vec2(frame.resolution()), glm::vec2(1.0f));
  const glm::vec2 fill =
      drawn_alone(*shown_in(at))
          ? glm::vec2(1.0f)
          : whole * std::min(pixels.x / whole.x, pixels.y / whole.y) / pixels;
  const auto look = _looks.find(*shown_in(at));
  const Look seen = look == _looks.end() ? Look{} : look->second;
  const glm::vec2 size = whole * seen.zoom / fill;
  const glm::vec2 offset = glm::vec2(room.offset) -
                           ((1.0f - fill) * 0.5f / fill + seen.from) * whole * seen.zoom;
  frame.hand_pointer(_shown, offset, size);
}

// The box drawn over the others at a point whose image shows there, behind its rows;
// none for none.
std::size_t Graph::image_under(glm::vec2 point) const {
  const std::size_t at = hit(point);
  if (at == no_box || _layout.placed()[at].frames || !shown_in(at))
    return no_box;
  return VP_VIEW::contains(cut(preview_of(at), *_area), point) ? at : no_box;
}

// The image of the box a drag with control holds goes as far as the pointer went, as a
// fraction of the box, as the output panel's image does (RV09); the box gone, the drag
// ends.
void Graph::pan_image(glm::vec2 to) {
  const std::string *const image =
      _panning < _boxes.boxes.size() ? shown_in(_panning) : nullptr;
  if (!image) {
    _panning = no_box;
    return;
  }
  const VP_VIEW::Rect shows = preview_of(_panning);
  _looks[*image].drag((to - _pointer) /
                      glm::max(glm::vec2(shows.extent), glm::vec2(1.0f)));
}

// The part of a box under the divider below its rows, inside its border, on screen, where
// its preview shows; none tall for a box showing none.
VP_VIEW::Rect Graph::preview_of(std::size_t at) const {
  const Placed &placed = _layout.placed()[at];
  const float width =
      static_cast<float>(selected(_boxes.boxes[at].name) ? selected_width : border_width);
  const glm::vec2 from = on_screen(glm::vec2(placed.at));
  const glm::vec2 to = on_screen(glm::vec2(placed.at + glm::ivec2(placed.extent)));
  const float top = divider_of(at) + static_cast<float>(border_width);
  return between({from.x + width, std::min(top, to.y - width)},
                 {to.x - width, to.y - width},
                 VP_VIEW::role("panel"));
}

// Where the divider over a box's preview starts, on screen: where its rows end.
float Graph::divider_of(std::size_t at) const {
  const Placed &placed = _layout.placed()[at];
  return on_screen(glm::vec2(placed.at) +
                   glm::vec2(0.0f, static_cast<float>(placed.split)))
      .y;
}

// What each box shows under its rows, as entry_in finds it, for the layout to make room
// for: an image, or a file's rows, as many as its range names, or preview_rows from its
// first, as few as it has once read, none for one that could not be, and as few as
// code_most.
void Graph::lay_shows() {
  _shows.assign(_boxes.boxes.size(), {});
  for (std::size_t at = 0; at < _boxes.boxes.size(); ++at) {
    const std::string *const entry = entry_in(at);
    if (!entry)
      continue;
    if (shown_in(at)) {
      _shows[at].image = true;
      continue;
    }
    std::size_t rows = preview_rows;
    if (const std::optional<std::string_view> range = file_entry(*entry).second)
      try {
        const RowRange asked = range_of(*range);
        rows = asked.last - asked.first + 1;
      } catch (const std::runtime_error &) {
        // a range set by hand the graph would have refused: from the file's first row
      }
    if (const auto code = _code.find(*entry); code != _code.end())
      rows = std::min(rows, code->second.rows.size());
    _shows[at].code = std::min(rows, code_most);
  }
}

// The row naming what a box's preview shows, which a green arrow points at, and
// whether it is on the right, as a port written is: the port of the image its own node
// makes, the row of the node inside it whose image or file shows, or the row of its own
// file showing; or its name's, where that row does not show, as one past the rows the
// box has room for. None for a box showing no preview.
std::optional<std::pair<std::size_t, bool>> Graph::marked(std::size_t at) const {
  const Box &box = _boxes.boxes[at];
  const Placed &placed = _layout.placed()[at];
  if (placed.frames || placed.split >= static_cast<std::int32_t>(placed.extent.y))
    return std::nullopt;
  const std::span<const BoxRow> rows = rows_in(_boxes, at);
  // The row of a node inside the box holding a node.
  const auto inner = [&](std::string_view node) -> std::optional<std::size_t> {
    for (std::size_t row = 0; row < rows.size(); ++row)
      if (!rows[row].node.empty() && VP::within(node, rows[row].node))
        return row;
    return std::nullopt;
  };
  std::optional<std::pair<std::size_t, bool>> found;
  if (const std::string *const entry = entry_in(at)) {
    const std::string_view node =
        _previewed_nodes[static_cast<std::size_t>(entry - _previewed.data())];
    if (node != box.name) {
      if (const std::optional<std::size_t> row = inner(node))
        found = std::pair{*row, false};
    } else if (entry->find('/') == std::string::npos) {
      const std::string_view port = std::string_view(*entry).substr(node.size() + 1);
      for (std::size_t row = 0; row < box.ports && !found; ++row)
        if (rows[row].written == port)
          found = std::pair{row, true};
    } else {
      // A file's row, a lone stage drawn alone's too, as its rows would be.
      const std::string_view file = file_entry(*entry).first;
      const std::string_view name = file.substr(file.rfind('/') + 1);
      for (std::size_t row = box.ports; row < rows.size() && !found; ++row)
        if (rows[row].node.empty() && !rows[row].opens.empty() && rows[row].text == name)
          found = std::pair{row, false};
    }
  }
  if (!found)
    return std::pair{title_row, false};
  const std::size_t listed_end = placed.list_from + placed.listed;
  const bool cut = found->first >= listed_end && found->first < listed_end + placed.more;
  if (cut || Layout::slot_of(placed, found->first) >= Layout::shown_rows(placed))
    return std::pair{title_row, false};
  return found;
}

// A border and a fill, the border in the role of what the box is, wider and in the
// accent color while it is selected, and over the fill the band of its name, in a tone of
// that role; one holding boxes is filled over its rows alone, and framed below them, so
// the boxes inside it and the curves between them show. Each is cut at the area.
void Graph::write_box(std::span<VP_VIEW::Rect> rects,
                      std::uint32_t &written,
                      std::size_t at) const {
  const Box &shown = _boxes.boxes[at];
  const bool chosen = selected(shown.name);
  const float width = static_cast<float>(chosen ? selected_width : border_width);
  const std::vector<Weight> &weights = _heating.weights;
  const std::optional<std::uint32_t> state =
      at < weights.size() ? state_role(weights[at]) : std::nullopt;
  const std::uint32_t edge =
      chosen ? VP_VIEW::role("accent")
             : state.value_or(shown.role.value_or(VP_VIEW::role("border")));
  const Placed &placed = _layout.placed()[at];
  const bool holds = placed.frames;
  const glm::vec2 from = on_screen(glm::vec2(placed.at));
  const glm::vec2 to = on_screen(glm::vec2(placed.at + glm::ivec2(placed.extent)));
  const float below = holds
                          ? on_screen(glm::vec2(placed.at) +
                                      glm::vec2(0.0f, static_cast<float>(placed.inside)))
                                .y
                          : to.y;
  const auto add = [&](const VP_VIEW::Rect &rect) {
    if (const VP_VIEW::Rect shows = cut(rect, *_area);
        shows.extent.x != 0 && written < rects.size())
      rects[written++] = shows;
  };
  add(between(from, {to.x, below}, edge));
  const Fill fill =
      at < weights.size() ? fill_of(weights[at], _heating.heat, _heating.most) : Fill{};
  VP_VIEW::Rect inside =
      between(from + width, {to.x - width, holds ? below : to.y - width}, fill.role);
  inside.blend_role = fill.blend_role;
  inside.blend = fill.blend;
  add(inside);
  const float band =
      from.y +
      static_cast<float>(pad + static_cast<std::int32_t>(_laid_cell.y)) * _pan_zoom.zoom;
  VP_VIEW::Rect banner =
      between(from + width,
              {to.x - width, std::min(band, holds ? below : to.y - width)},
              VP_VIEW::role("panel"));
  banner.blend_role = shown.role.value_or(VP_VIEW::role("border"));
  banner.blend = title_tone;
  add(banner);
  if (const std::optional<VP_VIEW::Rect> toggle = toggle_of(at)) {
    // Framed alike on and off, so it reads as a button either way; while on, a smaller
    // square inside is lit in the accent, as the output panel's lit button.
    const bool on = shown.name == _interact;
    const glm::vec2 low(toggle->offset);
    const glm::vec2 high = low + glm::vec2(toggle->extent);
    const auto edge_width = static_cast<float>(border_width);
    add(between(low, high, on ? VP_VIEW::role("accent") : VP_VIEW::role("border")));
    add(between(low + edge_width, high - edge_width, VP_VIEW::role("panel")));
    if (on) {
      const float inset = std::round((high.x - low.x) / 2.0f * toggle_lit_inset);
      add(between(low + inset, high - inset, VP_VIEW::role("accent")));
    }
  }
  if (holds) {
    add(between({from.x, below}, {from.x + width, to.y}, edge));
    add(between({to.x - width, below}, to, edge));
    add(between({from.x, to.y - width}, to, edge));
  } else if (placed.split < static_cast<std::int32_t>(placed.extent.y)) {
    // The divider over its preview, in the accent while the pointer is on it or drags it.
    const float line = divider_of(at);
    const bool lit = (_hovered.box == at && _hovered.divider) ||
                     (_grab && _grab->divider && _grab->box == at);
    add(between({from.x + width, line},
                {to.x - width, line + static_cast<float>(border_width)},
                lit ? VP_VIEW::role("accent") : edge));
  }
  const std::span<const BoxRow> rows = rows_in(_boxes, at);
  const float half = mark_size * _pan_zoom.zoom / 2.0f;
  for (std::size_t row = 0; row < shown.ports; ++row)
    for (const bool right : {false, true})
      if (!(right ? rows[row].written : rows[row].text).empty() &&
          ((right ? rows[row].written_layers : rows[row].read_layers) & _layers) != 0) {
        const glm::vec2 middle = port_of(at, row, right);
        if (right) {
          add(between(middle - half, middle + half, VP_VIEW::role("accent")));
          continue;
        }
        const float step = 2.0f * half / static_cast<float>(arrow_steps);
        for (std::uint32_t at_step = 0; at_step < arrow_steps; ++at_step) {
          const float x = middle.x - half + step * static_cast<float>(at_step);
          const float y = half * static_cast<float>(arrow_steps - at_step) /
                          static_cast<float>(arrow_steps);
          add(between(
              {x, middle.y - y}, {x + step, middle.y + y}, VP_VIEW::role("accent")));
        }
      }
}

// The corners of the box the pointer is over, which a drag pulls, while nothing else is
// dragged: two short arms along its edges from each, muted, and in the accent color the
// one under the pointer; on a box selected, whose border is the accent's, in a tint of
// it, and the one under the pointer in the text's color, so they mark its border rather
// than break it.
void Graph::write_corners(std::span<VP_VIEW::Rect> rects, std::uint32_t &written) const {
  if (_hovered.box == no_box || (_grab && !_grab->corner) || _dragging || _select_from)
    return;
  const bool chosen = selected(_boxes.boxes[_hovered.box].name);
  const std::uint32_t arms = chosen ? VP_VIEW::role("highlight") : VP_VIEW::role("muted");
  const std::uint32_t pulled = chosen ? VP_VIEW::role("text") : VP_VIEW::role("accent");
  const VP_VIEW::Rect shown = box(_hovered.box);
  const glm::vec2 low(shown.offset);
  const glm::vec2 high = low + glm::vec2(shown.extent);
  const float arm = corner_in(shown, corner_arm);
  for (const bool left : {true, false})
    for (const bool top : {true, false}) {
      const std::uint32_t role = _hovered.corner == glm::bvec2(left, top) ? pulled : arms;
      const glm::vec2 at{left ? low.x : high.x, top ? low.y : high.y};
      const glm::vec2 inward{left ? 1.0f : -1.0f, top ? 1.0f : -1.0f};
      for (const glm::vec2 along :
           {glm::vec2(arm, corner_width), glm::vec2(corner_width, arm)})
        if (const VP_VIEW::Rect mark = cut(between(glm::min(at, at + inward * along),
                                                   glm::max(at, at + inward * along),
                                                   role),
                                           *_area);
            mark.extent.x != 0 && written < rects.size())
          rects[written++] = mark;
    }
}

// Its four edges, as wide as a box's border and in the accent color, over the boxes.
void Graph::write_select_box(std::span<VP_VIEW::Rect> rects,
                             std::uint32_t &written) const {
  const VP_VIEW::Rect swept = select_box(*_select_from);
  if (swept.extent.x == 0 || swept.extent.y == 0 || written + select_rects > rects.size())
    return;
  const glm::ivec2 from = swept.offset;
  const glm::ivec2 last = from + glm::ivec2(swept.extent) - border_width;
  const auto width = static_cast<std::uint32_t>(border_width);
  const glm::uvec2 across{swept.extent.x, width};
  const glm::uvec2 down{width, swept.extent.y};
  constexpr std::uint32_t accent = VP_VIEW::role("accent");
  rects[written++] = {.offset = from, .extent = across, .role = accent};
  rects[written++] = {.offset = {from.x, last.y}, .extent = across, .role = accent};
  rects[written++] = {.offset = from, .extent = down, .role = accent};
  rects[written++] = {.offset = {last.x, from.y}, .extent = down, .role = accent};
}

// From where the shift press began to the pointer, either way, cut at the area.
VP_VIEW::Rect Graph::select_box(glm::vec2 from) const {
  const glm::ivec2 low(glm::round(glm::min(from, _pointer)));
  const glm::ivec2 high(glm::round(glm::max(from, _pointer)));
  return cut({.offset = low, .extent = glm::uvec2(high - low)}, *_area);
}

// A box's name a cell in from its left, between its pads, in the role of what the box is,
// and each row a row below it, in its role: a port read a cell in from the left edge,
// and one written as far in from the right; then the rows of the files they show. Each
// box in the order drawn, its rows cut at the boxes drawn after it that it lies under,
// and where the box ends, a cell in from its right and above the boxes inside it, a
// character at a time, as a person makes it smaller: its name losing what it starts
// with, at a / or a -, after ..., so a path keeps its last names, and a row what it ends
// with, and a port written, right of the port read on its row, moving no further left
// than the rows start.
void Graph::write_labels(VP::Cook &frame, glm::uvec2 cell) {
  Labels written{frame.write(_labels),
                 frame.write(_characters),
                 static_cast<float>(_font->font.cell.x)};
  const auto margin = static_cast<float>(name_margin * cell.x);
  const auto wide = static_cast<float>(cell.x);
  for (std::size_t drawn = 0; drawn < _order.size(); ++drawn) {
    const std::size_t at = _order[drawn];
    const VP_VIEW::Rect shown = cut(box(at), *_area);
    _over.clear();
    for (const VP_VIEW::Rect &cover : std::span(_covers).subspan(drawn + 1))
      if (touches(cover, shown))
        _over.push_back(cover);
    const Placed &placed = _layout.placed()[at];
    const glm::vec2 text = glm::vec2(placed.at) + glm::vec2(margin, pad);
    const glm::ivec2 extent(placed.extent);
    const glm::vec2 far = glm::vec2(
        placed.at + glm::ivec2(extent.x, placed.frames ? placed.inside : placed.split));
    const float end = far.x - margin;
    const auto room = [&](float right) {
      return cut(between(on_screen({text.x, static_cast<float>(placed.at.y)}),
                         on_screen({right, far.y}),
                         0),
                 *_area);
    };
    // The green arrow at the name of what its preview shows, a row's or its own.
    const std::optional<std::pair<std::size_t, bool>> mark = marked(at);
    const auto arrow = [&](glm::vec2 at_cell, std::string_view shape, float right) {
      write_row(on_screen(at_cell),
                shape,
                VP_VIEW::role("string"),
                cell,
                room(right),
                _over,
                written);
    };
    fit(_title,
        _boxes.boxes[at].title,
        static_cast<std::size_t>(
            std::max(end - text.x -
                         static_cast<float>(mark && mark->first == title_row ? shown_mark
                                                                             : 0) *
                             wide,
                     0.0f) /
            wide));
    write_row(on_screen(text),
              _title,
              _boxes.boxes[at].role.value_or(VP_VIEW::role("accent")),
              cell,
              room(end),
              _over,
              written);
    if (mark && mark->first == title_row)
      arrow(text + glm::vec2(static_cast<float>(_title.size()) * wide, 0.0f), " <", end);
    const std::span<const BoxRow> rows = rows_in(_boxes, at);
    for (std::size_t slot = 0; slot < Layout::shown_rows(placed); ++slot) {
      const std::size_t row = Layout::row_at(placed, slot);
      const glm::vec2 left =
          text + glm::vec2(0.0f, static_cast<float>((slot + 1) * cell.y));
      if (row == more_row) {
        _more.clear();
        std::format_to(std::back_inserter(_more), more_text, placed.more);
        write_row(on_screen(left),
                  _more,
                  VP_VIEW::role("muted"),
                  cell,
                  room(end),
                  _over,
                  written);
        continue;
      }
      const std::string &port = rows[row].written;
      const float right = std::max(text.x, end - static_cast<float>(port.size()) * wide);
      const bool pointed = mark && mark->first == row;
      if (!rows[row].text.empty())
        write_row(on_screen(left),
                  rows[row].text,
                  rows[row].role,
                  cell,
                  room(port.empty() ? end : right - wide),
                  _over,
                  written);
      if (pointed && !mark->second)
        arrow(left + glm::vec2(static_cast<float>(rows[row].text.size()) * wide, 0.0f),
              " <",
              end);
      if (!port.empty())
        write_row(on_screen({right, left.y}),
                  port,
                  rows[row].role,
                  cell,
                  room(end),
                  _over,
                  written);
      if (pointed && mark->second)
        arrow({right - static_cast<float>(shown_mark) * wide, left.y}, "> ", end);
    }
  }
  // The rows of the files the boxes show, after every box's own text, so rows past the
  // room cut no box's name.
  for (std::size_t drawn = 0; drawn < _order.size(); ++drawn) {
    const std::size_t at = _order[drawn];
    const std::vector<CodeRow> *const code = code_in(at);
    if (!code)
      continue;
    const VP_VIEW::Rect room = cut(preview_of(at), *_area);
    _over.clear();
    for (const VP_VIEW::Rect &cover : std::span(_covers).subspan(drawn + 1))
      if (touches(cover, room))
        _over.push_back(cover);
    const Placed &placed = _layout.placed()[at];
    write_code(*code,
               glm::vec2(static_cast<float>(placed.at.x) + margin,
                         static_cast<float>(placed.at.y + placed.split + pad)),
               cell,
               room,
               written);
  }
  frame.write(_labels, written.label_count);
  frame.write(_characters, written.character_count);
}

// A file's rows in the preview's place under a box's own: from the top of that
// part down, each run in the editor's role for it, cut at that part and under the boxes
// drawn over it; the blanks a run starts with take no Label, as they draw nothing.
void Graph::write_code(std::span<const CodeRow> code,
                       glm::vec2 text,
                       glm::uvec2 cell,
                       const VP_VIEW::Rect &room,
                       Labels &written) const {
  const auto wide = static_cast<float>(cell.x);
  const auto bottom =
      static_cast<float>(room.offset.y) + static_cast<float>(room.extent.y);
  for (std::size_t row = 0; row < code.size(); ++row) {
    const glm::vec2 left = text + glm::vec2(0.0f, static_cast<float>(row * cell.y));
    if (on_screen(left).y >= bottom)
      break;
    const std::span<const std::pair<std::size_t, std::uint32_t>> runs = code[row].runs;
    const std::string_view line = code[row].text;
    for (std::size_t run = 0; run < runs.size(); ++run) {
      const auto [from, role] = runs[run];
      const std::size_t to = run + 1 < runs.size() ? runs[run + 1].first : line.size();
      const std::size_t inked = std::min(line.find_first_not_of(' ', from), to);
      if (inked == to)
        continue;
      write_row(on_screen(left + glm::vec2(static_cast<float>(inked) * wide, 0.0f)),
                line.substr(inked, to - inked),
                role,
                cell,
                room,
                _over,
                written);
    }
  }
}

// What of the row shows, a Label a piece: inside the area, and not under a box over it,
// which glyphs cuts its characters at, so a row half out of view, or half under a box,
// shows the rest; each piece holds only the characters it shows. Its cells are the
// font's at zoom 1 at the graph's zoom, which holds the font's, so the glyphs the font
// drew at its zoom show at their size from home.
void Graph::write_row(glm::vec2 at,
                      std::string_view row,
                      std::uint32_t role,
                      glm::uvec2 cell,
                      const VP_VIEW::Rect &room,
                      std::span<const VP_VIEW::Rect> over,
                      Labels &written) const {
  const glm::vec2 size = glm::vec2(cell) * _pan_zoom.zoom;
  const VP_VIEW::Rect whole = cut(
      between(at, at + glm::vec2(static_cast<float>(row.size()) * size.x, size.y), role),
      room);
  if (whole.extent.x == 0 || whole.extent.y == 0)
    return;
  const Pieces shown = uncovered(whole, over);
  for (const VP_VIEW::Rect &piece : std::span(shown.rects).first(shown.count)) {
    const glm::vec2 low(piece.offset);
    const glm::vec2 high = low + glm::vec2(piece.extent);
    const auto first =
        static_cast<std::size_t>(std::max(std::floor((low.x - at.x) / size.x), 0.0f));
    const std::size_t last = std::min(
        static_cast<std::size_t>(std::max(std::ceil((high.x - at.x) / size.x), 0.0f)),
        row.size());
    if (first >= last)
      continue;
    const glm::ivec2 offset(
        glm::round(at + glm::vec2(static_cast<float>(first) * size.x, 0.0f)));
    written.add({.offset = offset,
                 .extent = glm::uvec2(glm::max(glm::ivec2(high) - offset, glm::ivec2(0))),
                 .role = role,
                 .scale = _pan_zoom.zoom / _drawn,
                 .cut = glm::uvec2(glm::max(glm::ivec2(low) - offset, glm::ivec2(0)))},
                row.substr(first, last - first));
  }
}

// Each curve along its waypoints: straight from one to the next, round each corner on a
// quarter circle as wide as half a lane, so two lanes side by side turn apart, or less
// where a line is too short for it; and where it bends, from one to the next with its
// handles reaching half the way across, and at least least_reach, so one running back to
// the left still bends round; or, as the manhattan param asks, straight from its first
// waypoint to its last. A curve goes whole, even with an end out of view: the curves part
// cuts it at the area's edge, which the ground hands it, so a curve to a box dragged out
// runs to the edge.
void Graph::write_curves(VP::Cook &frame) {
  const std::span<VP_VIEW::Curve> curves = frame.write(_curves);
  std::uint32_t written = 0;
  std::uint32_t role = 0;
  const auto add = [&](glm::vec2 from, glm::vec2 to, glm::vec2 leave, glm::vec2 arrive) {
    if (written < curves.size())
      curves[written++] = {
          .from = from, .to = to, .leave = leave, .arrive = arrive, .role = role};
  };
  const std::span<const Waypoint> waypoints = _layout.waypoints();
  const std::span<const Route> routes = _layout.routes();
  // The curves under the pointer last, so they show over the others, in the text's color,
  // the nearest last of all.
  const std::size_t count = routes.size() + _hovered_curves.size();
  for (std::size_t drawn = 0; drawn < count; ++drawn) {
    const bool over = drawn >= routes.size();
    const std::size_t end = over ? _hovered_curves[count - 1 - drawn].second : drawn;
    if (end >= routes.size() || (!over && hovered(end)) || !layer_shown(end))
      continue;
    const Route &route = routes[end];
    role = over ? VP_VIEW::role("text")
                : layer_roles[static_cast<std::size_t>(_boxes.ends[end].layer)];
    const std::span<const Waypoint> way = waypoints.subspan(route.first, route.count);
    if (!_manhattan && way.size() > 1) {
      const glm::vec2 from = on_screen(way.front().at);
      const glm::vec2 to = on_screen(way.back().at);
      add(from, to, (to - from) / 3.0f, (to - from) / 3.0f);
      continue;
    }
    for (std::size_t at = 0; at + 1 < way.size(); ++at) {
      const glm::vec2 from = on_screen(way[at].at);
      const glm::vec2 to = on_screen(way[at + 1].at);
      if (way[at].bends) {
        const glm::vec2 reach = bend_reach(from, to);
        add(from, to, reach, reach);
        continue;
      }
      const glm::vec2 along = glm::normalize(to - from);
      const glm::vec2 start = from + along * corner(way, at);
      const float round = corner(way, at + 1);
      const glm::vec2 stop = to - along * round;
      if (stop != start)
        add(start, stop, (stop - start) / 3.0f, (stop - start) / 3.0f);
      if (round > 0.0f) {
        const glm::vec2 next = glm::normalize(on_screen(way[at + 2].at) - to);
        add(stop, to + next * round, along * round * quarter, next * round * quarter);
      }
    }
  }
  frame.write(_curves, written);
}

// While no box lies under the pointer and no drag goes on.
void Graph::curves_under(glm::vec2 point) {
  _hovered_curves.clear();
  if (_hovered.box != no_box || _grab || _dragging || _select_from ||
      !inside(*_area, point))
    return;
  curves_near(_layout.routes(),
              _layout.waypoints(),
              _manhattan,
              _pan_zoom,
              glm::vec2(_area->offset),
              point,
              _hovered_curves);
  std::erase_if(_hovered_curves,
                [&](const auto &near) { return !layer_shown(near.second); });
}

// Whether a curve's layer shows, as the relations param names the layers: a layer hidden
// hides its curves alone, so no box moves as a layer turns.
bool Graph::layer_shown(std::size_t end) const {
  return (_layers & bit_of(_boxes.ends[end].layer)) != 0;
}

bool Graph::hovered(std::size_t end) const {
  return std::ranges::any_of(_hovered_curves,
                             [&](const auto &near) { return near.second == end; });
}

// The box whose row for the rows past listed_room the pointer is over, while no drag goes
// on; none for none.
std::size_t Graph::more_under() const {
  if (_hovered.box == no_box || _hovered.corner || _grab || _dragging || _select_from)
    return no_box;
  return row_under(_hovered.box) == more_row ? _hovered.box : no_box;
}

// The name or row of the box the pointer is over, whole, where the box cuts it short,
// while no drag goes on; empty for none.
std::string Graph::cut_under() const {
  if (_hovered.box == no_box || _hovered.corner || _grab || _dragging || _select_from)
    return {};
  return cut_short(_boxes,
                   _layout.placed()[_hovered.box],
                   _hovered.box,
                   row_under(_hovered.box),
                   _laid_cell);
}

// The rows of the curve under the pointer, a row each of the curves when several share
// the place, as a lane's do, of a box's rows past listed_room, or of its name or row cut
// short, whole, and where they show; with control over a box's image, what control does
// there.
void Graph::write_tip() {
  _tip->clear();
  *_tip_place = {};
  if (!_menu_shown.empty())
    return; // what lies under the menu shows no tip through it
  const glm::ivec2 cell(_font->font.cell);
  if (const std::size_t at = _control ? image_under(_pointer) : no_box; at != no_box) {
    const std::string &image = *shown_in(at);
    const auto look = _looks.find(image);
    _tip->push_back(
        {.label = told_look(image, look == _looks.end() ? 1.0f : look->second.zoom)});
  } else if (toggle_under(_pointer) != no_box)
    _tip->push_back({.label = std::string(interact_param)});
  else if (_hovered_more < _boxes.boxes.size() && cell.x > 0)
    tell_more(*_tip,
              rows_in(_boxes, _hovered_more)
                  .subspan(_layout.placed()[_hovered_more].list_from +
                               _layout.placed()[_hovered_more].listed,
                           _layout.placed()[_hovered_more].more),
              static_cast<std::size_t>(std::max(
                  static_cast<std::int32_t>(_area->extent.x) / cell.x - tip_margin, 1)));
  else if (std::string whole = cut_under(); !whole.empty())
    _tip->push_back({.label = std::move(whole)});
  else if (_hovered.box < _heating.weights.size() && !_hovered.corner &&
           told(_heating.weights[_hovered.box]) && cell.x > 0)
    tell_cost(*_tip,
              _boxes.boxes[_hovered.box].title,
              _heating.weights[_hovered.box],
              static_cast<std::size_t>(std::max(
                  static_cast<std::int32_t>(_area->extent.x) / cell.x - tip_margin, 1)));
  else if (_hovered_curves.size() == 1 && _built_flat)
    tell(*_tip,
         _boxes,
         _hovered_curves.front().second,
         *_built_flat,
         _relations->relations,
         _base);
  else if (_built_flat)
    for (const auto &[near, end] : _hovered_curves)
      if (std::string joined = joins(_boxes, end, *_built_flat); !joined.empty())
        _tip->push_back({.label = std::move(joined)});
  if (_tip->empty() || cell.y <= 0)
    return;
  cut_tip(*_tip,
          static_cast<std::size_t>(
              std::max(static_cast<std::int32_t>(_area->extent.y) / cell.y - 2, 0)));
  *_tip_place = tip_place(*_tip, cell, _pointer, *_area);
}

// The radius of the corner a curve turns at a waypoint, on screen: none at its ends,
// where it bends, or where it goes on straight.
float Graph::corner(std::span<const Waypoint> way, std::size_t at) const {
  if (at == 0 || at + 1 >= way.size() || way[at - 1].bends || way[at].bends)
    return 0.0f;
  const glm::vec2 in = way[at].at - way[at - 1].at;
  const glm::vec2 out = way[at + 1].at - way[at].at;
  if (in.x * out.y - in.y * out.x == 0.0f)
    return 0.0f;
  const float half_lane = static_cast<float>(_laid_cell.x) / 2.0f;
  return std::min({half_lane, glm::length(in) / 2.0f, glm::length(out) / 2.0f}) *
         _pan_zoom.zoom;
}

// Of a frame, only its rows hide what lies under them, so a press on its inside is one on
// the ground.
std::size_t Graph::hit(glm::vec2 at) const {
  for (std::size_t drawn = _order.size(); drawn-- > 0;)
    if (const std::size_t box = _order[drawn];
        box < _layout.placed().size() && VP_VIEW::contains(cut(solid(box), *_area), at))
      return box;
  return no_box;
}

// A corner of a box, its own or one past a frame's rows, where the box drawn over the
// others lies, or none: from a little outside the box's edges to a little in from them.
Under Graph::under(glm::vec2 point) const {
  if (!inside(*_area, point))
    return {};
  for (std::size_t drawn = _order.size(); drawn-- > 0;) {
    const std::size_t at = _order[drawn];
    if (at >= _layout.placed().size())
      continue;
    const VP_VIEW::Rect shown = box(at);
    const glm::vec2 low(shown.offset);
    const glm::vec2 high = low + glm::vec2(shown.extent);
    const float reach = corner_in(shown, corner_reach);
    const bool left = point.x < low.x + reach;
    const bool top = point.y < low.y + reach;
    const bool near = point.x >= low.x - corner_out && point.x < high.x + corner_out &&
                      point.y >= low.y - corner_out && point.y < high.y + corner_out;
    if (near && (left || point.x >= high.x - reach) && (top || point.y >= high.y - reach))
      return {at, glm::bvec2(left, top)};
    if (const Placed &placed = _layout.placed()[at];
        !placed.frames && placed.split < static_cast<std::int32_t>(placed.extent.y) &&
        point.x >= low.x && point.x < high.x &&
        std::abs(point.y - divider_of(at)) <= divider_reach)
      return {.box = at, .corner = std::nullopt, .divider = true};
    if (VP_VIEW::contains(cut(solid(at), *_area), point))
      return {at, std::nullopt};
  }
  return {};
}

// Last in the order raised, so it is drawn last among the boxes beside it, and so is each
// box holding it, so it shows over every box.
void Graph::raise(std::string_view name) {
  if (const auto found = std::ranges::find(_boxes.boxes, name, &Box::name);
      found != _boxes.boxes.end() && found->parent != no_box)
    raise(_boxes.boxes[found->parent].name);
  std::erase(_raised, name);
  _raised.emplace_back(name);
  draw_order(_boxes, _raised, _order);
}

glm::vec2 Graph::port_of(std::size_t box, std::size_t row, bool right) const {
  const Placed &placed = _layout.placed()[box];
  const float across = right ? static_cast<float>(placed.extent.x) : 0.0f;
  return on_screen(glm::vec2(placed.at) +
                   glm::vec2(across, _layout.row_in(box, row, _laid_cell)));
}

glm::vec2 Graph::on_screen(glm::vec2 at) const {
  return glm::vec2(_area->offset) + _pan_zoom.on_screen(at);
}

VP_VIEW::Rect Graph::box(std::size_t at) const {
  const Placed &placed = _layout.placed()[at];
  return between(on_screen(glm::vec2(placed.at)),
                 on_screen(glm::vec2(placed.at + glm::ivec2(placed.extent))),
                 0);
}

VP_VIEW::Rect Graph::solid(std::size_t at) const {
  const Placed &placed = _layout.placed()[at];
  const auto rows =
      placed.frames ? placed.inside : static_cast<std::int32_t>(placed.extent.y);
  return between(
      on_screen(glm::vec2(placed.at)),
      on_screen(glm::vec2(placed.at) +
                glm::vec2(static_cast<float>(placed.extent.x), static_cast<float>(rows))),
      0);
}

VP_OPERATOR(Graph);
