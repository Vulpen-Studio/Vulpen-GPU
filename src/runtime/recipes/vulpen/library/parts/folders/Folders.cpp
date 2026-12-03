#include "contracts/Editors.h"
#include "contracts/Font.h"
#include "contracts/Item.h"
#include "contracts/Palette.h"
#include "contracts/Rect.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "shared/Kinds.h"
#include "shared/Paths.h"
#include "shared/Presented.h"
#include "shared/Scroll.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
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

namespace {

// "For every one that asketh receiveth; and he that seeketh findeth; and to him that
// knocketh it shall be opened." Luke 11:10

// What a row starts with: a folder shut, a folder open, or a file, whose name then lines
// up with a folder's beside it, in ASCII, as the font draws only that.
constexpr std::string_view shut_mark = "+ ";
constexpr std::string_view open_mark = "- ";
constexpr std::string_view file_mark = "  ";
constexpr std::size_t level_cells = 2; // blanks a level further down the tree
// Blanks before every row, so the tree starts clear of the panel's left edge.
constexpr std::size_t margin_cells = 2;
// Frames between listings of the folders shown, so a file another program makes or
// removes shows within two seconds at 60 a second, as the relations part reads anew.
constexpr std::uint64_t every = 120;
// Rows listed at most, so a folder of many thousand files keeps the part bounded (A03).
constexpr std::size_t row_room = 4096;
// Pixels the rows keep from the area's edges: the room a list's column draws its frame
// in, round the place it is handed, so the frame stays inside the area.
constexpr std::int32_t edge_room = 4;
constexpr std::string_view root_param = "root";
constexpr std::string_view open_param = "open";

// A row of the tree, a folder or a file: its path from the root, by /, a folder's with no
// / at its end, and how far down the tree it is.
struct Row {
  std::string path;
  std::size_t depth = 0;
  bool folder = false;

  bool operator==(const Row &) const = default;
};

std::string_view name_of(std::string_view path) {
  return path.substr(path.rfind('/') + 1);
}

// The cells a row's label takes, a byte each, as a list counts them: the margin, its
// level's blanks, its mark and its name, a folder's with a / after it.
std::size_t cells_of(const Row &row) {
  return margin_cells + row.depth * level_cells + shut_mark.size() +
         name_of(row.path).size() + (row.folder ? 1 : 0);
}

// The folders and files under a root folder as rows of a tree, for a list to show and a
// hit to press: under a folder its open param names, the folders and files it holds, a
// level further in, folders first. A press on a folder sends the line that opens or
// shuts it, a param set of the folders open, so a save keeps them and a replay opens
// them again (V08); on a file, open, whose owner hands it to the editor holding it, or
// to the preview of an image, so a file shows in one tab (V06). It lists the folders
// shown again every two seconds, and as a line moves or removes a file, so what another
// program changes shows too. The wheel scrolls it, and the thumbs of a bar down its
// right edge and one across its bottom, which show while a row, or a row's end, does not;
// it hands the list the rows in view alone, as many as a list shows, from the first
// column in view. The file the editor in focus shows is lit, as current. A right press
// on a row opens the menu menu.ini gives a file or a folder of the tree, which hit sends
// as a tab's. tree show opens the folders down to a path, as presses on them would, and
// brings its row into view, lit.
class Folders final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string name = node.name();
    const auto connected = [&](std::string_view port) {
      return std::ranges::any_of(
          node.view().connections, [&](const VP::Connection &connection) {
            return std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
              return to.node == name && to.port == port;
            });
          });
    };
    _root = rooted(node);
    _open = node.sets(open_param) ? split_names(node.param<std::string>(open_param))
                                  : std::vector<std::string>();
    std::ranges::sort(_open);
    _name = name;
    _view = node.view_name();
    _area = &node.input<VP_VIEW::Rect>("area");
    _font = &node.input<VP_VIEW::Metrics>("font");
    _editors = connected("editors") ? &node.input<VP_VIEW::Editors>("editors") : nullptr;
    _typed = connected("typed") ? &node.input<VP_VIEW::Typed>("typed") : nullptr;
    _items = &node.output<VP_VIEW::Items>("rows");
    _place = &node.output<VP_VIEW::Rect>("place");
    _thumbs = node.upload<VP_VIEW::Rect>("thumbs", 2);
    _show =
        node.command("tree show <path>",
                     "opens the folders holding a file or a folder in the tree, by its "
                     "path, as presses on them do, and brings its row into view, lit, "
                     "showing the tree's panel");
    node.output<VP_VIEW::Items>("tabs") = {
        {.label = std::format("{}/", _root.filename().string()), .current = true}};
    // The open folders may differ, which a row's mark shows even where the rows are the
    // same: listed again, checked, and handed on.
    _listed_at.reset();
    _checked = false;
    _dirty = true;
  }

  void cook(VP::Cook &frame) override {
    if (!_listed_at || frame.index() - *_listed_at >= every ||
        !frame.files().moved().empty())
      relist(frame);
    scroll(frame);
    light();
    if (std::exchange(_dirty, false))
      hand_rows();
  }

  // The folders holding a file or a folder open, by the line a press on each sends, so a
  // save keeps them (V08), and the tree's panel shown, as a person asking for a row looks
  // at it; the row lit at once, and brought into view once the rows list it, after the
  // bind the line brings.
  void command(VP::Call &call) override {
    std::filesystem::path path(call.resolved(call.arguments().front()));
    if (path.filename().empty())
      path = path.parent_path();
    const std::filesystem::path below = below_root(call.files(), path);
    std::vector<std::string> folders = _listed_open;
    std::filesystem::path holding;
    for (auto step = below.begin(); std::next(step) != below.end(); ++step) {
      holding /= *step;
      if (const std::string folder = holding.generic_string();
          !std::ranges::binary_search(folders, folder))
        folders.insert(std::ranges::upper_bound(folders, folder), folder);
    }
    if (folders != _listed_open)
      call.commands().send(std::format(
          "{}: param set {} {} {}", _view, _name, open_param, joined_names(folders)));
    call.commands().send(std::format("{}: panel show {}", _view, _name));
    _revealing = below.generic_string();
    _revealing_listed = false;
    _lit = path;
    _dirty = true;
    call.reply(std::format("showed {} in the tree", _revealing));
  }

  // A path tree show takes, from the root: a file or a folder under it. The root, a path
  // outside it, or one naming nothing is refused (A02).
  std::filesystem::path below_root(VP::FilePort &files,
                                   const std::filesystem::path &path) const {
    const std::filesystem::path below = path.lexically_relative(_root);
    if (below.empty() || *below.begin() == "..")
      throw std::runtime_error(std::format("{} is outside {}, the folder the tree shows",
                                           path.generic_string(),
                                           _root.generic_string()));
    if (below == ".")
      throw std::runtime_error(std::format(
          "{} is the folder the tree shows, its tab: tree show takes what it holds",
          path.generic_string()));
    const std::vector<std::string> names = names_in(files, path.parent_path().string());
    const std::string name = path.filename().string();
    if (std::ranges::find(names, name) == names.end() &&
        std::ranges::find(names, name + '/') == names.end())
      throw std::runtime_error(
          std::format("{} is no file or folder", path.generic_string()));
    return below;
  }

  // The root param's folder, from the node's folder (RP02), or with none the folder of
  // the view the node runs in; whole, so its name names the tab.
  static std::filesystem::path rooted(VP::Bind &node) {
    std::filesystem::path root =
        node.sets(root_param)
            ? std::filesystem::path(node.folder()) / node.param<std::string>(root_param)
            : node.view().file.parent_path();
    root = root.lexically_normal();
    return root.has_filename() ? root : root.parent_path();
  }

  // The rows as the folders hold them now, and the cells the widest takes.
  void relist(VP::Cook &frame) {
    _listed_at = frame.index();
    // A row the listing after its folders opened still lacks never shows, as one past
    // row_room: its ask goes.
    if (!_revealing.empty() && std::exchange(_revealing_listed, true))
      _revealing.clear();
    _listing.clear();
    _listed_open.clear();
    walk(frame.files(), {}, 0);
    std::ranges::sort(_listed_open);
    if (_listing != _rows) {
      std::swap(_listing, _rows);
      _widest = 0;
      for (const Row &row : _rows)
        _widest = std::max(_widest, cells_of(row));
      _dirty = true;
    }
    if (!std::exchange(_checked, true)) {
      check(frame);
      _checked_open = _open;
    }
  }

  // Once a bind, a root that shows nothing, and a folder the open param names anew that
  // no row shows, are named, as a param set by hand may misspell one (A02). One it named
  // at the check before, which a rename or a remove took since, is no misspelling: a
  // press on a folder's row, or tree show, sets the param without it.
  void check(VP::Cook &frame) const {
    if (_rows.empty())
      frame.log(VP::Level::warn,
                std::format("{} holds no file and no folder to show: param {} names "
                            "the folder, from the node's folder",
                            _root.generic_string(),
                            root_param));
    std::vector<std::string> anew;
    std::ranges::set_difference(_open, _checked_open, std::back_inserter(anew));
    for (const std::string &folder : anew)
      if (!std::ranges::binary_search(_listed_open, folder))
        frame.log(VP::Level::warn,
                  std::format("param {} names {}, which is no folder under {} that "
                              "shows: a folder shows while the folders it is in are open",
                              open_param,
                              folder,
                              _root.generic_string()));
  }

  // A folder's rows, folders first, each kind in the order the file port lists them,
  // and under each open folder its own, a level further in.
  void walk(VP::FilePort &files, const std::string &from, std::size_t depth) {
    std::vector<std::string> names =
        names_in(files, (from.empty() ? _root : _root / from).string());
    std::ranges::stable_partition(
        names, [](const std::string &name) { return name.ends_with('/'); });
    for (std::string &name : names) {
      if (_listing.size() >= row_room)
        return;
      const bool folder = name.ends_with('/');
      if (folder)
        name.pop_back();
      std::string path =
          from.empty() ? std::move(name) : std::format("{}/{}", from, name);
      const bool open = folder && std::ranges::binary_search(_open, path);
      _listing.push_back({.path = path, .depth = depth, .folder = folder});
      if (!open)
        continue;
      _listed_open.push_back(path);
      walk(files, path, depth + 1);
    }
  }

  // The rows keep clear of the area's edges and of the bars down its right edge and
  // across its bottom, as many showing as fit, and as a list shows, never scrolled past
  // the last; across, as many columns as fit of those the widest row takes.
  void scroll(VP::Cook &frame) {
    const VP_VIEW::Rect &area = *_area;
    const glm::uvec2 room(2 * edge_room + Scroll::width);
    *_place = {.offset = area.offset + edge_room,
               .extent = glm::max(area.extent, room) - room};
    const glm::uvec2 cell = _font->font.cell;
    const std::size_t fit =
        cell.y == 0 ? 0 : std::min(_place->extent.y / cell.y, VP_VIEW::list_rows);
    const std::size_t across = cell.x == 0 ? 0 : _place->extent.x / cell.x;
    _scroll.fit(_rows.size(), fit, _rows.size() - std::min(_rows.size(), fit));
    _columns.fit(_widest, across, _widest - std::min(_widest, across));
    reveal(fit);
    pointed(frame, area);
    thumbs(frame, area);
    if (_scroll.first() == _first && fit == _fit && _columns.first() == _left)
      return;
    _first = _scroll.first();
    _fit = fit;
    _left = _columns.first();
    _dirty = true;
  }

  // The wheel over the area turns the rows, or the columns as it turns sideways or with
  // shift held, as the editor's, and a press on a bar's track holds its thumb, which the
  // pointer then moves until the press lets go. A press elsewhere is a row's, which hit
  // sends.
  void pointed(VP::Cook &frame, const VP_VIEW::Rect &area) {
    for (const VP::Event &event : frame.input().events())
      if (event.kind == VP::Event::Kind::pointer) {
        _pointer = event.at;
        _scroll.drag(_pointer, _scroll.track(area));
        _columns.drag(_pointer, _columns.track(area));
      } else if (event.kind == VP::Event::Kind::wheel &&
                 VP_VIEW::contains(area, _pointer)) {
        const glm::vec2 turn = _sideways ? glm::vec2(event.turn.y, 0.0f) : event.turn;
        _scroll.wheel(turn.y);
        _columns.wheel(turn.x);
      } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
        if (!event.down) {
          _scroll.release();
          _columns.release();
        } else if (!_scroll.press(_pointer, _scroll.track(area))) {
          _columns.press(_pointer, _columns.track(area));
        }
      } else if (event.kind == VP::Event::Kind::key && event.name == "shift") {
        _sideways = event.down;
      } else if (event.kind == VP::Event::Kind::focus && !event.down) {
        _sideways = false; // let go while the window had no focus, which no event says
      }
  }

  // The row tree show asked for, in view once the rows list it and a row fits, as its
  // panel shown again gives the area room: down, and across as far as its name shows,
  // from its start where it fits no more, which a deep row in a narrow tree needs.
  void reveal(std::size_t fit) {
    if (_revealing.empty() || fit == 0)
      return;
    const auto row = std::ranges::find(_rows, _revealing, &Row::path);
    if (row == _rows.end())
      return;
    _scroll.show(static_cast<std::size_t>(row - _rows.begin()));
    _columns.show(cells_of(*row) - 1);
    _columns.show(margin_cells + row->depth * level_cells + shut_mark.size());
    _revealing.clear();
  }

  // Each bar's thumb, while a row, or a row's end, does not show.
  void thumbs(VP::Cook &frame, const VP_VIEW::Rect &area) {
    const std::span<VP_VIEW::Rect> drawn = frame.write(_thumbs);
    std::size_t count = 0;
    for (const Scroll *bar : {&_scroll, &_columns})
      if (const std::optional<VP_VIEW::Rect> thumb = bar->thumb(bar->track(area)))
        drawn[count++] = *thumb;
    frame.write(_thumbs, count);
  }

  // The file the editor in focus shows, or the editor in focus last, or with neither
  // the first of the chain; none without editors.
  void light() {
    if (!_editors || _editors->empty())
      return;
    const auto named = [&](std::string_view name) -> const VP_VIEW::Editor * {
      const auto found =
          std::ranges::find_if(*_editors, [&](const VP_VIEW::Editor *editor) {
            return editor->name() == name;
          });
      return found == _editors->end() ? nullptr : *found;
    };
    if (_typed && _typed->focus != _last && named(_typed->focus))
      _last = _typed->focus;
    const VP_VIEW::Editor *const editor = named(_last);
    const std::string_view shown = (editor ? editor : _editors->back())->shown();
    if (shown == _shown)
      return;
    _shown = shown;
    _lit = std::filesystem::path(_shown).lexically_normal();
    _dirty = true;
  }

  // Only as they change, so a frame allocates nothing for them (CPP10).
  void hand_rows() {
    VP_VIEW::Items items;
    const std::size_t last = std::min(_rows.size(), _first + _fit);
    for (std::size_t at = _first; at < last; ++at)
      items.push_back(item_of(_rows[at]));
    if (items != *_items)
      *_items = std::move(items);
  }

  // A row as the list shows it: past the margin, two blanks a level, its mark and its
  // name, but the columns scrolled past, in its kind's role, a folder's warm or muted
  // when hidden; a press on it sends its line, and a right press its menu, by its whole
  // path, which the menus give the terminal from its prompt's folder; none for a path
  // holding a blank, which a line would take for two names. A row scrolled past whole
  // keeps a blank, as a list draws an Item with no label as a rule.
  VP_VIEW::Item item_of(const Row &row) const {
    const std::string_view name = name_of(row.path);
    const bool open = row.folder && std::ranges::binary_search(_listed_open, row.path);
    const std::string_view mark = !row.folder ? file_mark : open ? open_mark : shut_mark;
    const std::filesystem::path whole = (_root / row.path).lexically_normal();
    const std::string path = whole.generic_string();
    const std::uint32_t hidden = VP_VIEW::role("hidden");
    const std::string label =
        std::format("{}{}{}{}",
                    std::string(margin_cells + row.depth * level_cells, ' '),
                    mark,
                    name,
                    row.folder ? "/" : "");
    return {.label = label.size() > _left ? label.substr(_left) : std::string(1, ' '),
            .command =
                row.folder ? toggled(row.path, open) : std::format("open {}", path),
            .current = whole == _lit,
            .menu = path.find_first_of(" \t") != std::string::npos
                        ? std::string()
                        : std::format("menu {} for {}",
                                      row.folder ? "tree-folder" : "tree-file",
                                      path),
            .role = !row.folder             ? file_role(name)
                    : name.starts_with('.') ? hidden
                                            : VP_VIEW::role("folder")};
  }

  // The line that opens a folder shut, or shuts one open with every folder in it, so the
  // param names only folders that show; with none left, the param goes.
  std::string toggled(const std::string &path, bool open) const {
    std::vector<std::string> folders;
    const std::string inside = path + '/';
    for (const std::string &folder : _listed_open)
      if (!open || (folder != path && !folder.starts_with(inside)))
        folders.push_back(folder);
    if (!open)
      folders.insert(std::ranges::upper_bound(folders, path), path);
    return folders.empty()
               ? std::format("{}: param unset {} {}", _view, _name, open_param)
               : std::format("{}: param set {} {} {}",
                             _view,
                             _name,
                             open_param,
                             joined_names(folders));
  }

  std::filesystem::path _root;
  std::vector<std::string> _open; // as the param names them, sorted
  VP::Command _show;
  std::string _name;              // as a line names the node
  std::string _view;              // the one it runs in, where its lines go
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  const VP_VIEW::Editors *_editors = nullptr; // a connection's; none for none
  const VP_VIEW::Typed *_typed = nullptr;     // a connection's; none for none
  VP_VIEW::Items *_items = nullptr;           // the rows in view, for the list
  VP_VIEW::Rect *_place = nullptr;            // where the list shows them
  VP::Upload<VP_VIEW::Rect> _thumbs;          // the bars', while they show
  // The rows, and the open folders that show, sorted, as last listed, the frame it was
  // listed in, none before a bind's first, whether those the param names were checked
  // since the bind, and those it named at the check, sorted; the listing under way, kept
  // so a listing allocates less.
  std::vector<Row> _rows;
  std::size_t _widest = 0; // cells
  std::vector<std::string> _listed_open;
  std::optional<std::uint64_t> _listed_at;
  bool _checked = false;
  std::vector<std::string> _checked_open;
  std::vector<Row> _listing;
  // The first row in view and how many fit, and the first column, as the rows handed on
  // hold them; the pointer, as the events so far left it, and whether shift is held, so
  // the wheel scrolls across.
  Scroll _scroll;
  Scroll _columns{Scroll::Axis::across};
  std::size_t _first = 0;
  std::size_t _fit = 0;
  std::size_t _left = 0;
  glm::vec2 _pointer{};
  bool _sideways = false;
  // The editor in focus last, the file it shows, as it gave it, and what is lit, whole:
  // that file, or what tree show asked for, until the editor shows another; whether the
  // rows handed on differ from what they would be now.
  std::string _last;
  std::string _shown;
  std::filesystem::path _lit;
  // The row tree show asked for, by its path from the root, until it shows or is given
  // up, and whether a listing came since the ask.
  std::string _revealing;
  bool _revealing_listed = false;
  bool _dirty = true;
};

} // namespace

VP_OPERATOR(Folders);
