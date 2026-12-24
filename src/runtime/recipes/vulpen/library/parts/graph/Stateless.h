#pragma once

#include "Graph.h"

#include "runtime/View.h"
#include "shared/Connections.h"
#include "shared/Presented.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the sizes, keys and names the
// graph draws and reads by, and what it asks of a name, a path, a folder and a rect, each
// a function of what it is given, which reads none of the graph's own state.
namespace {

// "And he that talked with me had a golden reed to measure the city, and the gates
// thereof, and the wall thereof." Revelation 21:15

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
