#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"
#include "Arranged.h"
#include "Boxes.h"
#include "Covered.h"
#include "Layers.h"
#include "Layout.h"
#include "Stateless.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the level the graph shows, which
// a line, a press and the drawing read.
namespace {

// "In whom all the building fitly framed together groweth unto an holy temple in the
// Lord:" Ephesians 2:21

// What the boxes are built from, which are built anew once any of it differs, as an edit
// replaces the views and a rebuild of the schedule the ports. The views are told apart by
// where they are and never read: the frame after an edit frees them, before the graph
// cooks, so what a later line or key needs of them the boxes hold (F-400, A01).
struct Source {
  const void *edited = nullptr;
  const void *flat = nullptr;
  std::vector<const VP::View *> hosted; // each a box listing its top nodes
  // The ports of the view shown, its loose ones that a line could connect each a row.
  std::span<const VP::NodePort> ports;
  std::string inside; // the node whose inside shows; empty for the top
  // The folder shown in place of a view and the top of its repository; empty for none.
  std::string folder;
  std::string top;
  std::uint64_t changes = 0; // the relations' readings, and git's
  std::uint64_t git = 0;
  std::uint64_t manifest = 0; // the view's, as its file was last read
  bool extras = true;
  std::string
      isolate; // the boxes shown alone, as the isolate param names them; none: all

  bool operator==(const Source &other) const {
    return edited == other.edited && flat == other.flat && hosted == other.hosted &&
           ports.data() == other.ports.data() && ports.size() == other.ports.size() &&
           inside == other.inside && folder == other.folder && top == other.top &&
           changes == other.changes && git == other.git && manifest == other.manifest &&
           extras == other.extras && isolate == other.isolate;
  }
};

// The boxes of the view or the folder shown, one level of it, built and laid out again
// only as something changed, so a frame allocates nothing for them; the order they are
// drawn in; and the selection. A box is its place among them, no_box for none.
class Level {
public:
  // The view shown, whose boxes are built anew, as another view may have taken the place
  // in memory of the one they were built from; a selection in another view goes.
  void show(std::string_view view) {
    _shown = view;
    if (_selected_in != view)
      _selection.clear();
    _source.edited = nullptr;
    _source.flat = nullptr;
  }

  // The paths of the boxes are named from base.
  void build(const Source &source, Boxes boxes, std::filesystem::path base) {
    _source = source;
    _boxes = std::move(boxes);
    _base = std::move(base);
    draw_order(_boxes, _raised, _order);
    _laid = _placed = false;
  }

  // The lines the manifest's box lists are scrolled so many columns across and rows down.
  void lay_out(const Arranged &arranged,
               std::span<const Shows> shows,
               glm::uvec2 scrolled,
               glm::uvec2 cell) {
    _layout.lay_out(_boxes, arranged, shows, scrolled, cell);
    _cell = cell;
    _laid = _placed = true;
  }

  // Laid out again before the frame draws, as a box moved, grew or shrank.
  void lay_anew() {
    _laid = false;
  }

  bool laid() const {
    return _laid;
  }

  const std::string &shown() const {
    return _shown;
  }

  const Source &source() const {
    return _source;
  }

  bool of_folder() const {
    return !_source.folder.empty();
  }

  const std::filesystem::path &base() const {
    return _base;
  }

  const Boxes &boxes() const {
    return _boxes;
  }

  std::size_t size() const {
    return _boxes.boxes.size();
  }

  const Box &box(std::size_t at) const {
    return _boxes.boxes[at];
  }

  std::span<const BoxRow> rows(std::size_t at) const {
    return rows_in(_boxes, at);
  }

  const Layout &layout() const {
    return _layout;
  }

  // Where each box is, none before the first lay-out of the boxes there are: a level
  // built anew in a panel with no room is laid out no more, and the places the layout
  // holds are the boxes' before it, more than there are now or in another order (F-445).
  std::span<const Placed> placed() const {
    return _placed ? _layout.placed() : std::span<const Placed>();
  }

  const Placed &placed(std::size_t at) const {
    return _layout.placed()[at];
  }

  // Whether a curve's layer shows, by its end, of the layers given: a layer hidden hides
  // its curves alone, so no box moves as a layer turns.
  bool shows(std::size_t end, Shown layers) const {
    return (layers & bit_of(_boxes.ends[end].layer)) != 0;
  }

  // Whether a curve leaves or reaches a box, by its end.
  bool joins(std::size_t end, std::size_t box) const {
    return _boxes.ends[end].from == box || _boxes.ends[end].to == box;
  }

  // The font's cell the boxes are laid out in.
  glm::uvec2 cell() const {
    return _cell;
  }

  // The order the boxes are drawn in, the last over the others.
  std::span<const std::size_t> order() const {
    return _order;
  }

  // Last in the order, so it is drawn over every box, until another is raised.
  void raise(std::string_view name) {
    std::erase(_raised, name);
    _raised.emplace_back(name);
    draw_order(_boxes, _raised, _order);
  }

  void lower_all() {
    _raised.clear();
  }

  // The names selected in a view, which select may name before the graph shows it, as a
  // script's does before the first frame; none in any other view.
  std::span<const std::string> selection(std::string_view view) const {
    return _selected_in == view ? std::span<const std::string>(_selection)
                                : std::span<const std::string>();
  }

  std::span<const std::string> selection() const {
    return selection(_shown);
  }

  // Those, to change and select again.
  std::vector<std::string> chosen() const {
    return {selection().begin(), selection().end()};
  }

  bool selected(std::string_view name) const {
    return std::ranges::find(selection(), name) != selection().end();
  }

  // In place of what was selected, each raised.
  void select(std::vector<std::string> names, std::string_view view) {
    for (const std::string &name : names)
      raise(name);
    _selection = std::move(names);
    _selected_in = view;
  }

  // A box no line can name, as what lies outside, joins what is selected in the view
  // shown.
  void join(const std::string &name) {
    if (_selected_in != _shown)
      return;
    raise(name);
    _selection.push_back(name);
  }

  std::size_t find(std::string_view name) const {
    const auto found = std::ranges::find(_boxes.boxes, name, &Box::name);
    return found == _boxes.boxes.end()
               ? no_box
               : static_cast<std::size_t>(found - _boxes.boxes.begin());
  }

  // The boxes selected as an isolate param names them: in a folder shown each by its path
  // from the repository's top, so the same words name it in any work tree (RP02), and in
  // a view by its name; what lies outside has none.
  std::vector<std::string> selected_named() const {
    std::vector<std::string> named;
    for (const std::string &name : selection())
      if (const std::size_t at = find(name); at != no_box && box(at).role)
        named.push_back(of_folder() ? name.substr(name.find('/') + 1) : name);
    return named;
  }

  // The box the level shows a thing in: a node's or a view's by its name or its folder's
  // path, a folder's or a file's by its path, and a file paired with its header by the
  // header's box, which shows it in a row.
  std::size_t showing(std::string_view thing) const {
    const auto names = [&](const std::filesystem::path &path) {
      return !path.empty() && same_place(path, thing);
    };
    for (std::size_t at = 0; at < size(); ++at)
      if (box(at).name == thing || names(folder(at)) || names(box(at).opens) ||
          std::ranges::any_of(rows(at), names, &BoxRow::opens))
        return at;
    return no_box;
  }

  // The box that shows a node, as its own or one inside it; none for a node of another
  // level, or while a folder shows, whose boxes are its own folders' and files'.
  std::size_t holding(std::string_view node) const {
    for (std::size_t at = 0; !of_folder() && at < size(); ++at)
      if (!box(at).view && VP::within(node, box(at).name))
        return at;
    return no_box;
  }

  // The box of a file, by its path: its own, or the one of the header it is paired
  // with; none for a file only a node's or a folder's box lists.
  std::size_t file_box(const std::filesystem::path &file) const {
    return box_of_file(_boxes, file);
  }

  // A box's folder, as an absolute path: a folder's, a node's, a view's or a stray's.
  std::filesystem::path folder(std::size_t at) const {
    const Box &shown = box(at);
    if (of_folder())
      return folder_path(_source.top, shown.name);
    if (!shown.view)
      return _base / VP::path_of(shown.name);
    for (const BoxRow &row : rows(at))
      if (!row.opens.empty())
        return row.opens.parent_path(); // where its manifest is
    return {};
  }

  // A box as a line names it, as its menu's lines do: a node, a view or a folder no node
  // names yet by its name, a file or a folder by its path.
  std::string line_name(std::size_t at) const {
    const Box &named = box(at);
    if (named.view || named.stray || named.role == VP_VIEW::role("node"))
      return named.name;
    if (!named.opens.empty())
      return typed_path(named.opens);
    if (named.folder)
      return typed_path(folder(at));
    return named.name;
  }

private:
  std::string _shown; // empty for the start view
  Source _source;
  Boxes _boxes;
  std::filesystem::path _base;
  Layout _layout;
  glm::uvec2 _cell{};
  bool _laid = false;
  bool _placed = false; // laid out since they were built, if not as they are now
  std::vector<std::string> _raised; // by a press or select, by name, the last over all
  std::vector<std::size_t> _order;
  std::vector<std::string> _selection;
  std::string _selected_in;
};

} // namespace
