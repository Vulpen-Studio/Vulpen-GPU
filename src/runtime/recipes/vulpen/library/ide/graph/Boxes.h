#pragma once

#include "contracts/GitStatus.h"
#include "contracts/Palette.h"
#include "contracts/Relation.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Kinds.h"
#include "Arranged.h"
#include "Code.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.cpp includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the boxes the graph shows, a
// level of the view or of a folder at a time, what each lists, and the ends of the
// connections and the relations between them.
namespace {

// "In my Father's house are many mansions: if it were not so, I would have told you. I go
// to prepare a place for you." John 14:2

constexpr std::uint32_t node_room = 256; // boxes shown at most; the rest are cut
// The nodes, folders and files a box lists, at most, as large as its rows need; a row
// more stands for the rest, which the pointer over it shows, so a folder of many files
// stays a box one reads. Made larger it lists more, and smaller fewer.
constexpr std::size_t listed_room = 10;
// The rows of the view's manifest its box lists, at most, so most projects show whole.
constexpr std::size_t line_room = 40;
constexpr std::size_t no_box = static_cast<std::size_t>(-1);
// An end on a box's name, as a relation's, rather than on a row.
constexpr std::size_t title_row = no_box;
// What the one row of a folder no node names says.
constexpr std::string_view stray_row = "no node yet";
// The row standing for those a box lists that it has no room to show.
constexpr std::size_t more_row = no_box - 2;
// What a view's box calls what it draws into its window, which a connection may take.
constexpr std::string_view window_port = "window";
constexpr std::string_view manifest_name = "view.vlp";
// The title of the boxes standing for what lies outside the node the graph shows the
// inside of, whose rows a connection or a relation reaching in or out leaves or reaches.
constexpr std::string_view outside_title = "outside";
// Where an end shows while the box of what lies outside is not made yet.
constexpr std::size_t outside_box = no_box - 1;

// A row a box lists under its name: a port, the recipe its node uses, a node inside it,
// or a file. A port row holds a port the node reads, at the left edge, and one it writes,
// at the right, so a curve lands on the port it joins.
struct BoxRow {
  std::string text;    // the port read, the recipe, the node inside or the file
  std::string written; // the port written
  std::uint32_t role = VP_VIEW::role("text");
  std::filesystem::path opens; // what a press on it opens; empty for none
  std::string node;            // a node inside's, by its name in the view; empty for none
  // The layers of the curves that land on the port read and on the port written, a bit
  // each, by VP_VIEW::Layer, so a port whose curves are all hidden shows no mark.
  std::uint32_t read_layers = 0;
  std::uint32_t written_layers = 0;
  // Of a row of the manifest's box, each run of it in one role, as a CodeRow's; none for
  // a row of one role.
  std::vector<std::pair<std::size_t, std::uint32_t>> runs;
};

// A node, a view the view shown hosts, a folder or a file of the folder shown, or what
// lies outside the node or folder the graph shows the inside of, and the rows it lists:
// its ports first, then the recipe it uses, then the nodes inside it, then its files. A
// box holding nodes lists them, and shows them as boxes of their own once the graph shows
// its inside.
struct Box {
  std::string name;  // as select, the .ini and a line name it
  std::string title; // its first row: its name, past the node whose inside shows
  // What it is, which its border and its name show in: a node, a view, a folder or a
  // kind of file, as the theme names their roles; none for what lies outside.
  std::optional<std::uint32_t> role;
  bool view = false; // a view the view shown hosts
  // A node's or a folder's, whose inside zooming into it or a second press on it shows,
  // empty or not, as a shell goes into an empty folder.
  bool has_inside = false;
  // A folder's, in a folder shown, which its menu and a line name by its path, whatever
  // role a git mark gives it.
  bool folder = false;
  std::size_t first = 0; // its rows, in Boxes::rows
  std::size_t rows = 0;
  std::size_t ports = 0; // of its rows, the first, a port read or written on each
  // Of its rows, those it lists, the nodes, folders and files it holds, which show as its
  // room lets them, one row standing for the rest: from which, and how many.
  std::size_t list_from = 0;
  std::size_t listed = 0;
  std::filesystem::path opens; // a file's, which a press on its name opens
  // A folder of the level no node names, as one a node remove keep left, which every
  // load warns of (RV08); its name the node's it would be, which a right press makes it.
  bool stray = false;
  // The view's manifest's, whose rows are its sections and their words, line_room of
  // them, which control with the wheel scrolls.
  bool lines = false;
  // How often its shader runs, as the manifest counts it, which the band of its name
  // shows at its right end: a node's, and inside the node that of the one file run so
  // often, its .comp or its .vert, as x 1024, or x 6 x glyphs for a draw's vertices and
  // its instances; empty for a box that counts nothing, as a group's or a .frag's.
  std::string count;
};

// A curve: from the row of a writer's port to the row of a reader's, a reader each, or a
// relation's, from the box showing what a file names, as a header it includes, to the box
// showing the file, in its layer, so what is used comes before what uses it, as a
// writer comes before its readers.
struct End {
  std::size_t wire = 0; // the connection, or a box's relations of a layer, whose curves
                        // share their lanes
  std::size_t from = 0;
  std::size_t from_row = 0;
  std::size_t to = 0;
  std::size_t to_row = 0;
  VP_VIEW::Layer layer = VP_VIEW::Layer::flow;
};

// What the graph shows of a view or a folder, built again only when it or the level
// shown changes, so a frame allocates nothing for it: its nodes or its folders and files,
// then the views it hosts, or what lies outside.
struct Boxes {
  std::vector<Box> boxes;
  std::vector<BoxRow> rows;
  std::vector<End> ends;
  // By end, the relations its curve stands for, where the relations handed in hold them;
  // none for a connection's.
  std::vector<std::vector<std::size_t>> told;
  // The node or the folder whose inside shows, by name, which the tab names and no box
  // shows; empty at the top.
  std::string scope;
  // The node holding that node, by name, whose inside going up a level shows; empty where
  // that is the top.
  std::string above;
  // The connections of the view the boxes were built from, by a flow End's wire, which a
  // curve's tip and its menu name. A copy, as the boxes outlive that view: the frame
  // after an edit frees it, before the graph builds them anew (F-400, A01).
  std::vector<VP::Connection> connections;
  // The view's manifest, which its box lists and a node's tip tells the node's part of.
  ManifestRows manifest;
};

// A box's rows, as its first and count give them.
std::span<const BoxRow> rows_in(const Boxes &boxes, std::size_t box) {
  return std::span(boxes.rows).subspan(boxes.boxes[box].first, boxes.boxes[box].rows);
}

// The box of a view the view shown hosts, by its name; past the last for none.
std::size_t view_box(const Boxes &boxes, std::string_view name) {
  return static_cast<std::size_t>(
      std::ranges::find_if(boxes.boxes,
                           [&](const Box &box) { return box.view && box.name == name; }) -
      boxes.boxes.begin());
}

// The ports of a box, in the order the connections name them: those it reads and those
// it writes, each once; and by row, of what lies outside, the file or folder a relation
// reaching in or out there names, which a second press on the row opens.
struct Ports {
  std::vector<std::string> read;
  std::vector<std::string> written;
  std::vector<std::filesystem::path> opens;
};

// A port named once, however many connections name it; where it is among the others.
std::size_t port_row(std::vector<std::string> &ports, std::string_view port) {
  const auto found = std::ranges::find(ports, port);
  if (found != ports.end())
    return static_cast<std::size_t>(found - ports.begin());
  ports.emplace_back(port);
  return ports.size() - 1;
}

// A row of what lies outside naming a path a relation reaches, which opens it; what lies
// outside at the left lists only what it writes, and at the right only what it reads,
// so each row names one.
std::size_t
outside_row(Ports &ports, bool left, std::string_view name, std::string_view path) {
  const std::size_t row = port_row(left ? ports.written : ports.read, name);
  ports.opens.resize(std::max(ports.opens.size(), row + 1));
  ports.opens[row] = path;
  return row;
}

// A row a file's own box lists of the file: a line of it declaring what a manifest gives
// it or counts, as a relation says, which that relation's curve ends at; or what comes of
// a count, the numbers its runs get, which no curve ends at, under what the file
// declares of that count.
struct Taken {
  std::uint32_t line = 0;
  std::string said;
  VP_VIEW::Layer layer = VP_VIEW::Layer::engine;
  bool outcome = false;
};

// What the graph knows of the view's nodes while it builds the boxes: whether they are a
// folder's, each node's parent, the box showing it, the nodes by their folders, the boxes
// of the files of the folder shown, and of a header and its source, the row of each file
// and the files a row each; what lies outside the node whose inside shows, at the left,
// where connections reach in from, and at the right, where they reach out to; and where
// the paths outside it are named from.
struct Building {
  bool folders = false;
  std::vector<std::size_t> parents;
  std::vector<std::size_t> box_of_node;
  std::multimap<std::string, std::size_t, std::less<>> nodes_in;    // by folder
  std::map<std::string, std::size_t, std::less<>> file_boxes;       // by path
  std::map<std::string, std::size_t, std::less<>> file_rows;        // by path
  std::map<std::size_t, std::vector<std::filesystem::path>> paired; // by box
  std::map<std::string, std::vector<Taken>, std::less<>> taken;     // by path
  std::array<std::size_t, 2> outside{no_box, no_box};
  std::vector<Ports> ports;
  std::filesystem::path base;
  const VP_VIEW::GitStatus *git = nullptr; // a connection's; none for none
  bool extras = true; // what lies outside, and the files and folders named from a dot
  // What its isolate param names, each as it is given, a box's name, and as a whole path;
  // none: every box shows.
  std::vector<std::string> isolate;
  std::string manifest; // by path, whose lines its box lists; empty while none does
};

// Whether a file or a folder shows, by its name: one named from a dot, as .github or
// .gitignore, only with the extras.
bool shows(const Building &building, std::string_view name) {
  return building.extras || !name.starts_with('.');
}

// Whether a box holds a node: whose name is its own, or whose name and a dot start its
// own, as a box shows the nodes inside its node; or, joined by /, whose folder is a
// folder box's, or inside it. A level nests no box, so one box at most holds a node.
bool holds(std::string_view name, std::string_view node, char joins = '.') {
  return node == name || (node.starts_with(name) && node[name.size()] == joins);
}

// What isolate names, each as a whole path from the root, the top of the repository a
// folder shown is in or a view's folder, and as it is given, a box's name.
std::vector<std::string> named_of(std::vector<std::string> names,
                                  const std::filesystem::path &root) {
  std::vector<std::string> named;
  for (std::string &name : names) {
    named.push_back((root / name).lexically_normal().generic_string());
    named.push_back(std::move(name));
  }
  return named;
}

// Whether a box shows while isolate names some, by its name and its path: one named, one
// holding what is named, as the folder a file named is in or the node a node named is
// inside, so each level leads to it, and one inside what is named. The rest of the
// level then lies outside, as the rest of the repository does: what a box shown uses
// and what uses it stay rows there.
bool kept(const Building &building,
          std::string_view name,
          const std::filesystem::path &path) {
  const std::string at = path.lexically_normal().generic_string();
  const char joins = building.folders ? '/' : '.';
  return building.isolate.empty() ||
         std::ranges::any_of(building.isolate, [&](std::string_view named) {
           return holds(name, named, joins) || holds(named, name, joins) ||
                  (!at.empty() && (holds(at, named, '/') || holds(named, at, '/')));
         });
}

// What git says of a file or a folder, by its absolute path: none with no git connected.
VP_VIEW::GitMark git_of(const Building &building, const std::filesystem::path &path) {
  return building.git ? building.git->of(path.lexically_normal().generic_string())
                      : VP_VIEW::GitMark::none;
}

// A box git marks, as the tree marks its row: its name in the mark's role and its letter
// after its title, as M for changed. What the box is stays in its other fields, as a
// folder's in Box::folder.
void mark_git(Box &box, VP_VIEW::GitMark mark) {
  if (mark == VP_VIEW::GitMark::none)
    return;
  box.role = VP_VIEW::git_role(mark);
  box.title.append(1, ' ').append(1, VP_VIEW::git_letter(mark));
}

// The box showing a node: its own, or that of the node holding it that a box shows; none
// for a node outside the node whose inside shows.
std::size_t holder_of(const Building &building, std::size_t node) {
  for (std::size_t at = node; at != no_box; at = building.parents[at])
    if (building.box_of_node[at] != no_box)
      return building.box_of_node[at];
  return no_box;
}

// The box of what lies outside, at the left or the right, made as a curve first needs it.
// Its name, which the .ini keeps its place by, is its side, after the name of the node
// whose inside shows: with a blank, which no node's name holds.
std::size_t outside_of(Boxes &boxes, Building &building, bool left) {
  std::size_t &outside = building.outside[left ? 0 : 1];
  if (outside == no_box && building.extras && boxes.boxes.size() < node_room) {
    outside = boxes.boxes.size();
    const std::string side = std::format("{} {}", outside_title, left ? "left" : "right");
    boxes.boxes.push_back(
        {.name = boxes.scope.empty() ? side : std::format("{} {}", boxes.scope, side),
         .title = std::string(outside_title)});
    building.ports.emplace_back();
  }
  return outside;
}

// Where an end of a connection shows, a box and the port's name there: a view's box, the
// box showing its node, named from that box, as split.area on a dock's box, or outside,
// named whole, as the ports of the node whose inside shows are. No box, for a node no box
// shows and none is outside, as at the top with every box showing.
std::pair<std::size_t, std::string> shown(const Boxes &boxes,
                                          const Building &building,
                                          const VP::View &flat,
                                          const VP::Endpoint &end) {
  std::size_t box = no_box;
  if (end.view()) {
    box = view_box(boxes, end.node);
  } else if (const VP::Node *const node = flat.node(end.node)) {
    box = holder_of(building, static_cast<std::size_t>(node - flat.nodes.data()));
  } else {
    return {no_box, {}};
  }
  if (box < boxes.boxes.size()) {
    const std::string &holder = boxes.boxes[box].name;
    if (end.view() || end.node == holder)
      return {box, end.view() ? std::string(window_port) : end.port};
    return {box, std::format("{}.{}", end.node.substr(holder.size() + 1), end.port)};
  }
  if (boxes.scope.empty() && building.isolate.empty())
    return {no_box, {}};
  return {outside_box,
          end.view() ? std::format("{}.{}", end.node, window_port) : end.text()};
}

// The ports each box reads and writes, and a curve for each reader of each connection
// between two boxes, from where its writer shows to where the reader does. A connection
// inside one box, or wholly outside, draws nothing at this level.
void connect(Boxes &boxes, Building &building, const VP::View &flat) {
  for (std::size_t wire = 0; wire < flat.connections.size(); ++wire) {
    const VP::Connection &connection = flat.connections[wire];
    const auto [writer, written] = shown(boxes, building, flat, connection.from);
    for (const VP::Endpoint &to : connection.to) {
      const auto [shown_reader, read] = shown(boxes, building, flat, to);
      if (writer == no_box || shown_reader == no_box || writer == shown_reader)
        continue;
      const std::size_t from =
          writer == outside_box ? outside_of(boxes, building, true) : writer;
      const std::size_t reader =
          shown_reader == outside_box ? outside_of(boxes, building, false) : shown_reader;
      if (from == no_box || reader == no_box) {
        // What lies outside has no box with no extras, or no room: the port reaching it
        // keeps its row, so a box still says what it reads and writes.
        if (from != no_box)
          port_row(building.ports[from].written, written);
        if (reader != no_box)
          port_row(building.ports[reader].read, read);
        continue;
      }
      boxes.ends.push_back({.wire = wire,
                            .from = from,
                            .from_row = port_row(building.ports[from].written, written),
                            .to = reader,
                            .to_row = port_row(building.ports[reader].read, read)});
    }
  }
}

// The loose ports of the nodes a box shows that a line could connect, as another node's
// loose port holds what they hold the other way round, after the box's connected ones, so
// a right press on one offers that line; a node inside a box shows its own from that box,
// named from it, as its connections do.
void loose_ports(Boxes &boxes,
                 Building &building,
                 const VP::View &flat,
                 std::span<const VP::NodePort> ports) {
  for (const VP::NodePort &port : ports) {
    if (port.joined || port.alike.empty())
      continue;
    const auto [box, name] = shown(
        boxes,
        building,
        flat,
        VP::Endpoint{.node = std::string(port.node), .port = std::string(port.name)});
    if (box < boxes.boxes.size() && boxes.boxes[box].role == VP_VIEW::role("node")) {
      Ports &listed = building.ports[box];
      port_row(port.writes ? listed.written : listed.read, name);
    }
  }
}

// The folder holding a path, as the generic paths a relation names and the folders of the
// nodes hold them, cut at its last /, the root's own; empty for a name with none. On the
// text, as a reading's every relation asks for each folder holding what it names.
std::string_view folder_holding(std::string_view path) {
  const std::size_t slash = path.rfind('/');
  return slash == std::string_view::npos
             ? std::string_view()
             : path.substr(0, std::max<std::size_t>(slash, 1));
}

// A folder box's folder, as an absolute path: its name is its path from the folder
// holding top, the repository's.
std::filesystem::path folder_path(std::string_view top, std::string_view name) {
  return (std::filesystem::path(top).parent_path() / name).lexically_normal();
}

// The boxes showing a path: a file's box, or each box showing a node whose folder holds
// it, the deepest such folder's, as two nodes using one recipe share its folder; a
// folder named is its own, as a CMake word naming src/external-libraries names that
// folder's box, not the one holding it, and a manifest's node its node's. None for a path
// no box shows.
std::vector<std::size_t> boxes_showing(const Building &building, std::string_view path) {
  std::vector<std::size_t> showing;
  if (const auto file = building.file_boxes.find(path); file != building.file_boxes.end())
    return {file->second};
  for (std::string_view folder = path;
       showing.empty() && !folder.empty() && folder != "/";
       folder = folder_holding(folder)) {
    const auto [first, last] = building.nodes_in.equal_range(folder);
    for (auto node = first; node != last; ++node)
      if (const std::size_t box = holder_of(building, node->second);
          box != no_box && std::ranges::find(showing, box) == showing.end())
        showing.push_back(box);
  }
  return showing;
}

// The row of a path in the box of a header and its source; title_row, the box's name, in
// any other box.
std::size_t row_showing(const Building &building, std::string_view path) {
  const auto file = building.file_rows.find(path);
  return file == building.file_rows.end() ? title_row : file->second;
}

// What each file's own box lists of the file, in the file's order: a row each line of it
// that a relation says declares what a manifest gives it or counts; and under a count's,
// or last where the file declares nothing of it, as a .vert, the numbers its runs get.
// A header and its source's box keeps its files' rows, and a manifest's its own.
void take(Building &building, std::span<const VP_VIEW::Relation> relations) {
  constexpr std::uint32_t last = std::numeric_limits<std::uint32_t>::max();
  for (const VP_VIEW::Relation &relation : relations) {
    const CountWord *const word = relation.layer == VP_VIEW::Layer::runs
                                      ? count_said(relation.said).first
                                      : nullptr;
    if ((relation.taken.empty() && !word) || relation.to == building.manifest ||
        !building.file_boxes.contains(relation.to) ||
        building.file_rows.contains(relation.to))
      continue;
    std::vector<Taken> &rows = building.taken[relation.to];
    const std::uint32_t line = relation.taken.empty() ? last : relation.taken_line;
    const auto add = [&](std::string said, bool outcome) {
      if (std::ranges::none_of(rows, [&](const Taken &row) {
            return row.line == line && row.outcome == outcome && row.said == said;
          }))
        rows.push_back({.line = line,
                        .said = std::move(said),
                        .layer = relation.layer,
                        .outcome = outcome});
    };
    if (!relation.taken.empty())
      add(relation.taken, false);
    if (word)
      add(std::format(
              "{}  {}", word->builtin, run_numbers(count_said(relation.said).second)),
          true);
  }
  for (auto &[file, rows] : building.taken)
    std::ranges::stable_sort(rows, [](const Taken &a, const Taken &b) {
      return std::pair(a.line, a.outcome) < std::pair(b.line, b.outcome);
    });
}

// The row of a file's own box a relation's curve ends at: that of the line of the file
// declaring what the manifest gives it or counts; as row_showing where its box lists no
// such line, as a node's box and a file declaring nothing.
std::size_t row_taking(const Building &building, const VP_VIEW::Relation &relation) {
  const auto file = building.taken.find(relation.to);
  if (file != building.taken.end() && !relation.taken.empty())
    if (const auto row = std::ranges::find_if(file->second,
                                              [&](const Taken &taken) {
                                                return !taken.outcome &&
                                                       taken.line == relation.taken_line;
                                              });
        row != file->second.end())
      return static_cast<std::size_t>(row - file->second.begin());
  return row_showing(building, relation.to);
}

// The row of the file that says a relation: that of the line of the view's manifest
// saying it, as a param's, so its curve leaves from there; as row_showing for any other
// file.
std::size_t row_saying(const Boxes &boxes,
                       const Building &building,
                       const VP_VIEW::Relation &relation) {
  const std::vector<ManifestRow> &rows = boxes.manifest.rows;
  if (relation.from == building.manifest)
    if (const auto said = std::ranges::find(rows, relation.line, &ManifestRow::line);
        said != rows.end())
      return static_cast<std::size_t>(said - rows.begin());
  return row_showing(building, relation.from);
}

// A curve a relation between two boxes, from what is used to what uses it, so what is
// used comes a column before, as a writer comes before its readers: from the name of each
// box showing what the relation names, as a header included, to the name of each showing
// the file that says it, or the row of either file in a header and its source's box, or
// from or to a row of what lies outside naming it from where the graph shows; a relation
// inside one box, or wholly outside, draws nothing at this level. One box's relations of
// a layer share their lanes, once each, as do every box's of a layer reaching out to
// what uses them, one track a layer, and those of what lies outside reaching in, as most
// of a view's do, from its contracts and the principles its comments cite.
void relate(Boxes &boxes,
            Building &building,
            std::span<const VP_VIEW::Relation> relations,
            std::size_t wires) {
  boxes.told.resize(boxes.ends.size());
  for (std::size_t told = 0; told < relations.size(); ++told) {
    const VP_VIEW::Relation &relation = relations[told];
    // What the engine carries runs from the file the data leaves, as its relation says,
    // and a manifest's nodes from the manifest.
    const bool carried = relation.layer == VP_VIEW::Layer::engine || relation.onward;
    const std::string &used = carried ? relation.from : relation.to;
    const std::string &user = carried ? relation.to : relation.from;
    std::vector<std::size_t> froms = boxes_showing(building, used);
    std::vector<std::size_t> tos = boxes_showing(building, user);
    if (froms.empty() && tos.empty())
      continue;
    const auto named = [&](const std::string &path) {
      return std::filesystem::path(path)
          .lexically_proximate(building.base)
          .generic_string();
    };
    const std::size_t said = row_saying(boxes, building, relation);
    std::size_t from_row = carried ? said : row_showing(building, used);
    std::size_t to_row = carried ? row_taking(building, relation) : said;
    if (froms.empty()) {
      froms.push_back(outside_of(boxes, building, true));
      if (froms.back() == no_box)
        continue;
      from_row = outside_row(building.ports[froms.back()], true, named(used), used);
    }
    if (tos.empty()) {
      tos.push_back(outside_of(boxes, building, false));
      if (tos.back() == no_box)
        continue;
      to_row = outside_row(building.ports[tos.back()], false, named(user), user);
    }
    const auto layer = static_cast<std::size_t>(relation.layer);
    for (const std::size_t from : froms)
      for (const std::size_t to : tos) {
        // A box showing both ends holds it, as each box using one recipe holds the
        // recipe's own includes.
        if (std::ranges::find(tos, from) != tos.end())
          break;
        const std::size_t by = tos.front() == building.outside[1] ? node_room : from;
        const End end{.wire = wires + by * VP_VIEW::layer_names.size() + layer,
                      .from = from,
                      .from_row = from_row,
                      .to = to,
                      .to_row = to_row,
                      .layer = relation.layer};
        if (from == to)
          continue;
        auto same = std::ranges::find_if(boxes.ends, [&](const End &other) {
          return other.wire == end.wire && other.from == from && other.to == to &&
                 other.to_row == to_row && other.from_row == from_row;
        });
        if (same == boxes.ends.end()) {
          boxes.ends.push_back(end);
          boxes.told.emplace_back();
          same = boxes.ends.end() - 1;
        }
        boxes.told[static_cast<std::size_t>(same - boxes.ends.begin())].push_back(told);
      }
  }
}

// Each box's rows: its ports, a reader's and a writer's side by side, muted, then the
// recipe its node uses, whose row opens the recipe's manifest, then the nodes inside it,
// in the node's color as their boxes' names are, or a folder's, then its files, each
// opening itself, listed_room of them showing as its room lets them and a row for the
// rest, which the layout counts; the manifest's box its sections and their words. A
// view's box lists the nodes at its top, then the file it is hosted from; a header and
// its source's box, which has no ports, its files, from its first row, as their
// relations end there; a file's own box the lines of it declaring what a manifest gives
// it or counts, each in the role of the curve ending there; and what lies outside, whose
// rows are all ports, lists them, so many count as the rest do.
void list_rows(Boxes &boxes,
               std::size_t box,
               const Building &building,
               const VP::View &flat,
               const VP::Child *child,
               const VP::View *hosted) {
  Box &listed = boxes.boxes[box];
  const Ports &ports = building.ports[box];
  listed.first = boxes.rows.size();
  listed.ports = std::max(ports.read.size(), ports.written.size());
  for (std::size_t at = 0; at < listed.ports; ++at)
    boxes.rows.push_back(
        {.text = at < ports.read.size() ? ports.read[at] : std::string(),
         .written = at < ports.written.size() ? ports.written[at] : std::string(),
         .role = VP_VIEW::role("muted"),
         .opens = at < ports.opens.size() ? ports.opens[at] : std::filesystem::path()});
  const auto node = std::ranges::find(building.box_of_node, box);
  std::size_t contents = boxes.rows.size();
  if (node != building.box_of_node.end()) {
    const auto at = static_cast<std::size_t>(node - building.box_of_node.begin());
    const VP::Node &node_of = flat.nodes[at];
    if (node_of.uses())
      boxes.rows.push_back({.text = std::format("recipe {}", node_of.recipe),
                            .role = VP_VIEW::role("muted"),
                            .opens = node_of.folder / manifest_name});
    contents = boxes.rows.size();
    for (std::size_t inner = 0; inner < flat.nodes.size(); ++inner)
      if (building.parents[inner] == at) {
        const std::string held = flat.nodes[inner].name.substr(node_of.name.size() + 1);
        if (!shows(building, held))
          continue;
        boxes.rows.push_back(
            {.text = building.folders ? held + '/' : std::format("node {}", held),
             .role = building.folders ? VP_VIEW::role("folder") : VP_VIEW::role("node"),
             .node = building.folders ? std::string() : flat.nodes[inner].name});
      }
    for (const std::string &file : node_of.files)
      if (shows(building, file))
        boxes.rows.push_back({.text = file, .opens = node_of.folder / file});
  }
  if (const auto paired = building.paired.find(box); paired != building.paired.end())
    for (const std::filesystem::path &file : paired->second)
      boxes.rows.push_back({.text = file.filename().generic_string(), .opens = file});
  if (const auto taken = building.taken.find(listed.opens.generic_string());
      !listed.lines && taken != building.taken.end())
    for (const Taken &row : taken->second)
      boxes.rows.push_back({.text = row.said,
                            .role = layer_roles[static_cast<std::size_t>(row.layer)],
                            .opens = listed.opens});
  for (std::size_t top = 0; hosted && top < hosted->nodes.size(); ++top)
    if (const std::string &name = hosted->nodes[top].name;
        name.find('.') == std::string::npos)
      boxes.rows.push_back(
          {.text = std::format("node {}", name), .role = VP_VIEW::role("node")});
  if (listed.lines)
    for (const ManifestRow &row : boxes.manifest.rows)
      boxes.rows.push_back(
          {.text = row.shown.text, .opens = listed.opens, .runs = row.shown.runs});
  if (listed.stray)
    boxes.rows.push_back(
        {.text = std::string(stray_row), .role = VP_VIEW::role("muted")});
  listed.list_from = listed.role ? contents - listed.first : 0;
  listed.listed = listed.role ? boxes.rows.size() - contents : listed.ports;
  if (child)
    boxes.rows.push_back(
        {.text = child->file.filename().generic_string(), .opens = child->file});
  listed.rows = boxes.rows.size() - listed.first;
}

// The node whose inside shows: the scope named, empty or not, so a node made with no file
// yet can be gone into to make them; else none, and the top shows.
std::size_t scope_of(const VP::View &flat, std::string_view scope) {
  const VP::Node *const found = flat.node(scope);
  return found ? static_cast<std::size_t>(found - flat.nodes.data()) : no_box;
}

// Each node's parent, by the name each joins, a name looked up once.
std::vector<std::size_t> parents_of(const VP::View &flat, char joins) {
  std::map<std::string_view, std::size_t, std::less<>> named;
  for (std::size_t at = 0; at < flat.nodes.size(); ++at)
    named.emplace(flat.nodes[at].name, at);
  std::vector<std::size_t> parents(flat.nodes.size(), no_box);
  for (std::size_t at = 0; at < flat.nodes.size(); ++at) {
    const std::string_view name = flat.nodes[at].name;
    for (std::size_t dot = name.rfind(joins); dot != std::string_view::npos && dot > 0;
         dot = name.rfind(joins, dot - 1))
      if (const auto found = named.find(name.substr(0, dot)); found != named.end()) {
        parents[at] = found->second;
        break;
      }
  }
  return parents;
}

// How often a node's shader runs, as the band of a box's name shows it: its invocations,
// a number or the port whose buffer's length counts them, or a draw's vertices an
// instance and then its instances; empty for a node that counts nothing.
std::string count_of(const VP::Node &node) {
  if (node.invocations != 0)
    return std::format("x {}", node.invocations);
  if (!node.invocations_port.empty())
    return std::format("x {}", node.invocations_port);
  if (node.vertex_count == 0)
    return {};
  return node.instance_count.empty()
             ? std::format("x {}", node.vertex_count)
             : std::format("x {} x {}", node.vertex_count, node.instance_count);
}

// Whether a file is the one its node's count runs: a dispatch's .comp, or a draw's .vert,
// as its .frag runs once a pixel covered and its C++ once a frame.
bool counted_file(const VP::Node &node, std::string_view file) {
  return file.ends_with(node.counts_invocations() ? ".comp" : ".vert");
}

// The header a C or C++ source is the other half of, of its stem among the names of its
// folder, as Runtime.h is Runtime.cpp's; empty for a file that is no such source.
std::string header_of(const std::set<std::string, std::less<>> &names,
                      const std::filesystem::path &file) {
  static constexpr auto sources = std::to_array<std::string_view>({".cpp", ".cc", ".c"});
  static constexpr auto headers = std::to_array<std::string_view>({".h", ".hpp"});
  if (std::ranges::find(sources, file.extension().string()) == sources.end())
    return {};
  for (const std::string_view ending : headers)
    if (std::string header = file.stem().string() + std::string(ending);
        names.contains(header))
      return header;
  return {};
}

// The box of a file among a level's, by its path: its own, or the one of the header it is
// paired with, which lists it in a row; none for a file only the box of its node or its
// folder lists.
std::size_t box_of_file(const Boxes &boxes, const std::filesystem::path &file) {
  const auto whole = [](const std::filesystem::path &path) {
    return std::filesystem::absolute(path).lexically_normal();
  };
  const std::filesystem::path named = whole(file);
  for (std::size_t at = 0; at < boxes.boxes.size(); ++at) {
    const Box &box = boxes.boxes[at];
    if (!box.opens.empty() &&
        (whole(box.opens) == named ||
         (!box.lines &&
          std::ranges::any_of(std::span(boxes.rows).subspan(box.first, box.rows),
                              [&](const BoxRow &row) {
                                return !row.opens.empty() && whole(row.opens) == named;
                              }))))
      return at;
  }
  return no_box;
}

// The manifest a folder shown holds, by its path, as the first node of its tree is that
// folder; none for a folder holding none, or not read yet.
std::filesystem::path manifest_in(const VP::View &tree) {
  if (tree.nodes.empty())
    return {};
  const VP::Node &folder = tree.nodes.front();
  return std::ranges::find(folder.files, manifest_name) == folder.files.end()
             ? std::filesystem::path()
             : folder.folder / manifest_name;
}

// The files of the node or the folder whose inside shows, a box each, so a relation
// between two shows as a curve, a press on the name opening it; but a
// header and its sources, which include one another, one box named by their stem, a row
// a file, the header first. A box's name is its node's and its file's joined by /, the
// header's for its sources too, which no node's name holds. The manifest of a folder
// shown lists what it says, as a view's does at the view's top. The shader the node's
// count runs shows that count, as the node's own box does a level up.
void file_boxes(Boxes &boxes, Building &building, const VP::Node &folder) {
  const std::set<std::string, std::less<>> names(folder.files.begin(),
                                                 folder.files.end());
  std::multimap<std::string, std::filesystem::path, std::less<>> sources; // by header
  for (const std::string &file : folder.files)
    if (std::string header = header_of(names, file); !header.empty())
      sources.emplace(std::move(header), folder.folder / file);
  for (const std::string &file : folder.files) {
    if (boxes.boxes.size() >= node_room)
      return;
    if (!header_of(names, file).empty() || !shows(building, file))
      continue;
    std::vector<std::filesystem::path> paired{folder.folder / file};
    const auto [first, last] = sources.equal_range(file);
    for (auto source = first; source != last; ++source)
      paired.push_back(source->second);
    std::string name = std::format("{}/{}", folder.name, file);
    if (std::ranges::none_of(paired, [&](const std::filesystem::path &path) {
          return kept(building, name, path);
        }))
      continue;
    const std::size_t box = boxes.boxes.size();
    const bool manifest = building.folders && file == manifest_name;
    if (manifest)
      building.manifest = paired.front().generic_string();
    VP_VIEW::GitMark git =
        VP_VIEW::GitMark::none; // a header's and its sources', changed first
    for (const std::filesystem::path &path : paired)
      git = std::max(git, git_of(building, path));
    for (std::size_t row = 0; row < paired.size(); ++row) {
      building.file_boxes.emplace(paired[row].generic_string(), box);
      if (paired.size() > 1)
        building.file_rows.emplace(paired[row].generic_string(), row);
    }
    boxes.boxes.push_back(
        {.name = std::move(name),
         .title = paired.size() > 1 ? paired.front().stem().string() : file,
         .role = file_role(file),
         .opens = paired.front(),
         .lines = manifest,
         .count = counted_file(folder, file) ? count_of(folder) : std::string()});
    mark_git(boxes.boxes.back(), git);
    if (paired.size() > 1)
      building.paired.emplace(box, std::move(paired));
  }
}

// The boxes of the nodes inside the scope, or at the top for none, each titled past the
// scope's name, as many as there is room for.
void node_boxes(Boxes &boxes,
                Building &building,
                const VP::View &flat,
                std::size_t inside) {
  const std::size_t past = boxes.scope.empty() ? 0 : boxes.scope.size() + 1;
  for (std::size_t at = 0; at < flat.nodes.size(); ++at) {
    if (building.parents[at] != inside || boxes.boxes.size() >= node_room ||
        !shows(building, flat.nodes[at].name.substr(past)) ||
        !kept(building, flat.nodes[at].name, flat.nodes[at].folder))
      continue;
    const VP::Node &node = flat.nodes[at];
    building.box_of_node[at] = boxes.boxes.size();
    boxes.boxes.push_back({.name = node.name,
                           .title = node.name.substr(past),
                           .role = !building.folders ? VP_VIEW::role("node")
                                   : node.name.substr(past).starts_with('.')
                                       ? VP_VIEW::role("hidden")
                                       : VP_VIEW::role("folder"),
                           .has_inside = true,
                           .folder = building.folders,
                           .count = count_of(node)});
    if (building.folders)
      mark_git(boxes.boxes.back(), git_of(building, node.folder));
  }
}

// Has a path's relations land on the box made last, as a file's do on its own.
void lands(const Boxes &boxes, Building &building, const std::filesystem::path &file) {
  building.file_boxes.emplace(file.lexically_normal().generic_string(),
                              boxes.boxes.size() - 1);
}

// The boxes at the top that are no node's: the manifest's, which opens it, and one each
// view it hosts, which that view's own manifest shows as.
void top_boxes(Boxes &boxes, Building &building, const VP::View &edited) {
  if (const std::string manifest = edited.file.filename().generic_string();
      !building.folders && !manifest.empty() && boxes.boxes.size() < node_room &&
      kept(building, std::format("/{}", manifest), edited.file)) {
    boxes.boxes.push_back({.name = std::format("/{}", manifest),
                           .title = manifest,
                           .role = file_role(manifest),
                           .opens = edited.file,
                           .lines = true});
    mark_git(boxes.boxes.back(), git_of(building, edited.file));
    lands(boxes, building, edited.file);
    building.manifest = edited.file.lexically_normal().generic_string();
  }
  for (const VP::Child &child : edited.children)
    if (boxes.boxes.size() < node_room && kept(building, child.name, child.file)) {
      boxes.boxes.push_back({.name = child.name,
                             .title = child.name,
                             .role = VP_VIEW::role("view"),
                             .view = true});
      lands(boxes, building, child.file);
    }
}

// The strays' boxes: a file's, which opens it, and a folder's, named as a node inside the
// scope would be, which isolate names by that name.
void stray_boxes(Boxes &boxes,
                 Building &building,
                 const VP::View &edited,
                 std::span<const std::string> strays) {
  for (const std::string &stray : strays) {
    if (boxes.boxes.size() >= node_room)
      break;
    if (!shows(building, stray))
      continue;
    if (!stray.ends_with('/')) {
      std::string name = std::format("/{}", stray);
      const std::filesystem::path file = edited.file.parent_path() / stray;
      if (kept(building, name, file)) {
        boxes.boxes.push_back({.name = std::move(name),
                               .title = stray,
                               .role = file_role(stray),
                               .opens = file});
        lands(boxes, building, file);
      }
      continue;
    }
    const std::string bare = stray.substr(0, stray.size() - 1);
    std::string name =
        boxes.scope.empty() ? bare : std::format("{}.{}", boxes.scope, bare);
    if (kept(building, name, {}))
      boxes.boxes.push_back({.name = std::move(name),
                             .title = stray,
                             .role = VP_VIEW::role("hidden"),
                             .stray = true});
  }
}

// Each box's rows, a hosted view's listing its top nodes.
void list_every_row(Boxes &boxes,
                    const Building &building,
                    const VP::View &flat,
                    const VP::View &edited,
                    std::span<const VP::View *const> hosted) {
  for (std::size_t box = 0; box < boxes.boxes.size(); ++box) {
    const auto child = static_cast<std::size_t>(
        std::ranges::find(edited.children, boxes.boxes[box].name, &VP::Child::name) -
        edited.children.begin());
    const bool view = boxes.boxes[box].view && child < edited.children.size();
    list_rows(boxes,
              box,
              building,
              flat,
              view ? &edited.children[child] : nullptr,
              view && child < hosted.size() ? hosted[child] : nullptr);
  }
}

// Each row's layers, those of the ends written from it and read into it.
void layer_rows(Boxes &boxes) {
  for (const End &end : boxes.ends) {
    const auto layer = std::uint32_t{1} << static_cast<std::size_t>(end.layer);
    if (end.from_row < boxes.boxes[end.from].ports)
      boxes.rows[boxes.boxes[end.from].first + end.from_row].written_layers |= layer;
    if (end.to_row < boxes.boxes[end.to].ports)
      boxes.rows[boxes.boxes[end.to].first + end.to_row].read_layers |= layer;
  }
}

// The boxes of a view as it runs, each recipe a node uses unfolded, or of a folder, a
// level at a time. With a scope: the boxes of the nodes and files inside it, named from
// it, none for an empty one; and beside them what lies outside it, where connections and
// relations reach in at the left and out at the right, the scope's own ports and files
// among them. The tab names the scope, so no box shows it. With none: the boxes of the
// nodes at the top, of the view's manifest, and of the views it hosts, each listing its
// top nodes. The strays are the level's folders no node names, each ending with /, and
// at the top the files no node holds. A node of the view as edited is its own; one a
// recipe brings is not, nor a folder or a file. The paths outside are named from base.
// Every layer's curves are ends, so the boxes and where they show are the same whichever
// layers show; the graph draws only theirs. With git, a file or a folder a remote lacks
// is marked, as the tree marks its row. With no extras, what lies outside shows no box,
// and the curves reaching it none, nor do the files and folders named from a dot, so
// the level's own boxes fill the area. The manifest's rows are its box's, and what a
// node's tip tells.
Boxes boxes_of(const VP::View &edited,
               const VP::View &flat,
               std::string_view scope,
               std::span<const VP_VIEW::Relation> relations,
               std::span<const VP::View *const> hosted,
               const std::filesystem::path &base,
               bool folders,
               std::span<const std::string> strays,
               std::span<const VP::NodePort> ports,
               const VP_VIEW::GitStatus *git,
               bool extras,
               std::vector<std::string> isolate,
               ManifestRows manifest) {
  Boxes boxes;
  boxes.manifest = std::move(manifest);
  Building building{.folders = folders,
                    .parents = parents_of(flat, folders ? '/' : '.'),
                    .base = base,
                    .git = git,
                    .extras = extras,
                    .isolate = std::move(isolate)};
  building.box_of_node.assign(flat.nodes.size(), no_box);
  for (std::size_t at = 0; at < flat.nodes.size(); ++at)
    building.nodes_in.emplace(flat.nodes[at].folder.generic_string(), at);
  const std::size_t inside = scope_of(flat, scope);
  if (inside != no_box) {
    boxes.scope = flat.nodes[inside].name;
    if (const std::size_t holder = building.parents[inside]; !folders && holder != no_box)
      boxes.above = flat.nodes[holder].name;
  }
  boxes.connections = flat.connections;
  const auto level = [&] {
    node_boxes(boxes, building, flat, inside);
    if (inside != no_box)
      file_boxes(boxes, building, flat.nodes[inside]);
    else
      top_boxes(boxes, building, edited);
    stray_boxes(boxes, building, edited, strays);
  };
  level();
  // A level holding nothing isolate names shows whole, as a person who went there asked.
  if (boxes.boxes.empty() && !building.isolate.empty()) {
    building.isolate.clear();
    level();
  }
  building.ports.resize(boxes.boxes.size());
  connect(boxes, building, flat);
  loose_ports(boxes, building, flat, ports);
  take(building, relations);
  relate(boxes, building, relations, flat.connections.size());
  list_every_row(boxes, building, flat, edited, hosted);
  layer_rows(boxes);
  return boxes;
}

} // namespace
