// The folders part's operator. It runs past 800 lines (CPP12), as a class in the unnamed
// namespace, so that two copies of the part never clash, keeps its methods to one file.
#include "contracts/Editors.h"
#include "contracts/Font.h"
#include "contracts/GitStatus.h"
#include "contracts/Item.h"
#include "contracts/Palette.h"
#include "contracts/Rect.h"
#include "contracts/Trees.h"
#include "contracts/Typed.h"
#include "runtime/Operator.h"
#include "shared/Connections.h"
#include "shared/HandOn.h"
#include "shared/Ini.h"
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
// Blanks and git's letter after a name a git-status part marks, which every row keeps
// room for, so the rows' width stays as git's marks come and go.
constexpr std::size_t git_cells = 2;
// The ports a tree node chains by, the trees before it and those it hands on.
constexpr std::string_view before_port = "before";
constexpr std::string_view trees_port = "trees";
// Frames between listings of the folders shown, so a file another program makes or
// removes shows within two seconds at 60 a second, as the relations part reads anew.
constexpr std::uint64_t every = 120;
// Rows listed at most, so a folder of many thousand files keeps the part bounded (A03).
constexpr std::size_t row_room = 4096;
// Pixels the rows keep from the area's edges, so the text does not touch them.
constexpr std::int32_t edge_room = 4;
constexpr std::string_view root_param = "root";
// The open folders, joined by commas, in quotes where one holds a blank, so param set
// reads the value as one word, and the part reads it back without them (F-237).
constexpr std::string_view open_param = "open";
// Its kind while its kind param names none, its recipe's name, which a line the desk
// shown holds no tree for names.
constexpr std::string_view own_kind = "folders";

// A row of the tree, a folder or a file: its path from the root, by /, a folder's with no
// / at its end, and how far down the tree it is.
struct Entry {
  std::string path;
  std::size_t depth = 0;
  bool folder = false;

  bool operator==(const Entry &) const = default;
};

std::string_view name_of(std::string_view path) {
  return path.substr(path.rfind('/') + 1);
}

// The cells a row's label takes, a byte each, as a list counts them: the margin, its
// level's blanks, its mark and its name, a folder's with a / after it, and room for git's
// letter.
std::size_t cells_of(const Entry &row) {
  return margin_cells + row.depth * level_cells + shut_mark.size() +
         name_of(row.path).size() + (row.folder ? 1 : 0) + git_cells;
}

// The folders and files under a root folder as rows of a tree, for a list to show: under
// a folder its open param names, what it holds, a level further in, folders first. A
// press on a row selects it, lit as current, and hands the tree the keys; on a folder it
// sends the line that opens or shuts it, a param set of the folders open, so a save keeps
// them and a replay opens them again (V08), and the second press of a double click on a
// file sends open, whose owner hands it to the editor or to an image's preview (V06). A
// right press selects the row and opens the menu menu.ini gives a file or a folder of the
// tree. The keys then move the selection and send the lines a press would. It lists the
// folders shown again every two seconds, and as a line moves or removes a file, so what
// another program changes shows too. The wheel scrolls it, as do the thumbs of a bar down
// its right edge and one across its bottom, which show while a row, or a row's end, does
// not; it hands the list the rows in view alone. The file the editor in focus shows is
// selected as it changes, and tree show selects a path, opening the folders down to it.
class Folders final : public VP::Operator, public VP_VIEW::Tree {
  void bind(VP::Bind &node) override {
    const std::string name = node.name();
    const VP::View &view = node.view();
    _root = rooted(node);
    _asked_root = _outside = false;
    _open = node.sets(open_param)
                ? split_names(VP::unquoted(node.param<std::string>(open_param)))
                : std::vector<std::string>();
    std::ranges::sort(_open);
    _name = name;
    _view = node.view_name();
    _project = node.sets(project_param)
                   ? std::optional(node.param<std::string>(project_param))
                   : std::nullopt;
    _kind = node.sets(kind_param) ? node.param<std::string>(kind_param)
                                  : std::string(own_kind);
    _area = &node.input<VP_VIEW::Rect>("area");
    _font = &node.input<VP_VIEW::Metrics>("font");
    _editors = connected(view, name, "editors") ? &node.input<VP_VIEW::Editors>("editors")
                                                : nullptr;
    _typed =
        connected(view, name, "typed") ? &node.input<VP_VIEW::Typed>("typed") : nullptr;
    _git =
        connected(view, name, "git") ? &node.input<VP_VIEW::GitStatus>("git") : nullptr;
    _git_seen.reset();
    _items = &node.output<VP_VIEW::Items>("rows");
    _place = &node.output<VP_VIEW::Rect>("place");
    _thumbs = node.upload<VP_VIEW::Rect>("thumbs", 2);
    // The trees before it come through a connection to its before, and it hands them on
    // with itself; the last of the chain, whose trees no tree node's before takes,
    // registers tree show for them all.
    _head = std::ranges::none_of(view.connections, [&](const VP::Connection &c) {
      return c.from.node == name && c.from.port == trees_port &&
             std::ranges::any_of(
                 c.to, [](const VP::Endpoint &to) { return to.port == before_port; });
    });
    _before = connected(view, name, before_port)
                  ? &node.input<VP_VIEW::Trees>(before_port)
                  : nullptr;
    _trees = &node.output<VP_VIEW::Trees>(trees_port);
    *_trees = _before ? *_before : VP_VIEW::Trees{};
    _trees->push_back(this);
    if (_head)
      _show =
          node.command("tree show <path>",
                       "opens the folders holding a file or a folder in the tree, by its "
                       "path, as presses on them do, and brings its row into view, "
                       "selected, showing the tree's panel");
    _tabs = &node.output<VP_VIEW::Items>("tabs");
    *_tabs = {{.label = std::format("{}/", _root.filename().string()), .current = true}};
    // The open folders may differ, which a row's mark shows even where the rows are the
    // same: listed again, checked, and handed on.
    _listed_at.reset();
    _asked_open.reset();
    _checked = false;
    _dirty = true;
    // A desk carried to a renamed view sets the project param anew, after the frame it
    // showed the view in: the view current then is asked about again.
    _followed.reset();
  }

  // The keys before the rows scroll, so a row a key selects comes into view in the frame.
  void cook(VP::Cook &frame) override {
    root_outside(frame);
    if (_head && _typed && tree_named(_typed->focus))
      _last_tree = _typed->focus;
    if (!_listed_at || frame.index() - *_listed_at >= every ||
        !frame.files().moved().empty())
      relist(frame);
    follow(frame);
    if (_typed)
      for (const VP::Event &event : _typed->to(_name))
        if (event.kind == VP::Event::Kind::key && event.down)
          key(frame, event.name);
    scroll(frame);
    light();
    if (_git && _git->changes != _git_seen) {
      _git_seen = _git->changes;
      _dirty = true;
    }
    if (std::exchange(_dirty, false))
      hand_rows();
  }

  // Only the last of the chain registers tree show, for the trees it was handed and
  // itself, and acts on the tree of the desk shown that target finds, refused while that
  // desk holds none.
  void command(VP::Call &call) override {
    VP_VIEW::Tree *const tree =
        target([&](std::string_view name) { return call.view(name); },
               call.commands().current());
    if (!tree)
      throw std::runtime_error(desk_left_out(_kind, _kind));
    tree->show_path(call);
  }

  // The tree tree show acts on, as chain_target picks it: the one in focus, or in focus
  // last, of the desk shown, else that desk's first; none while that desk left its tree
  // out.
  template <class Find>
  VP_VIEW::Tree *target(const Find &view_of, std::string_view current) {
    return chain_target(
        *_trees,
        [&](std::string_view name) { return tree_named(name); },
        {_typed ? std::string_view(_typed->focus) : std::string_view(), _last_tree},
        view_of,
        current);
  }

  const std::string &name() const override {
    return _name;
  }

  const std::optional<std::string> &project() const override {
    return _project;
  }

  // The tree of that name; none for none.
  VP_VIEW::Tree *tree_named(std::string_view name) const {
    const auto found = std::ranges::find_if(
        *_trees, [&](const VP_VIEW::Tree *tree) { return tree->name() == name; });
    return found == _trees->end() ? nullptr : *found;
  }

  // The folders holding a file or a folder open, by the line a press on each sends, so a
  // save keeps them (V08), and the tree's panel shown first, where a docking part shows
  // panels, as a person asking for a row looks at it, so a show refused changes nothing;
  // the row selected at once, and brought into view once the rows list it, after the bind
  // the line brings.
  void show_path(VP::Call &call) override {
    std::filesystem::path path(call.resolved(call.arguments().front()));
    if (path.filename().empty())
      path = path.parent_path();
    const std::filesystem::path below = below_root(call.files(), path);
    if (registered("panel show", call.commands().usages()))
      call.commands().send(std::format("{}: panel show {}", _view, _name));
    reveal(call.commands(), path, below, false);
    call.reply(std::format("showed {} in the tree", _revealing));
  }

  // The folders holding a path below the root opened, by the param set line a save and
  // the desk's file keep, or with it the path too, a folder; its row selected and brought
  // into view as the rows are listed next.
  void reveal(VP::CommandPort &commands,
              const std::filesystem::path &path,
              const std::filesystem::path &below,
              bool opening) {
    const std::vector<std::string> &open = open_now();
    std::vector<std::string> folders = open;
    std::filesystem::path holding;
    for (auto step = below.begin(); step != below.end(); ++step) {
      holding /= *step;
      if (const std::string folder = holding.generic_string();
          (opening || std::next(step) != below.end()) &&
          !std::ranges::binary_search(folders, folder))
        folders.insert(std::ranges::upper_bound(folders, folder), folder);
    }
    if (folders != open) {
      const std::string named = VP::quoted(joined_names(folders));
      commands.send(
          std::format("{}: param set {} {} {}", _view, _name, open_param, named));
      _asked_open = folders;
    }
    // Each showed as it was sent, so a move that takes one before the next check, as
    // view rename after view rename does, makes it no misspelling.
    _checked_open = folders;
    _revealing = below.generic_string();
    _revealing_listed = false;
    _selected = path;
    _dirty = true;
  }

  // A desk's tree shows each view the desk shows, the first time it does in the run, as
  // its graph shows it: the view's folder open, selected and in view, as tree show does,
  // but for the panel, which stays as the person left it. The start view's desk does so
  // too, from the first frame, so its tree opens at the start view's folder, as its
  // graph shows that view. A view outside the root has nothing here to show.
  void follow(VP::Cook &frame) {
    if (!_project)
      return;
    const std::string_view current = frame.commands().current();
    if (_followed == current)
      return;
    _followed = std::string(current);
    const VP::View *const view = frame.view(current);
    if (!view || std::ranges::find(_followed_views, current) != _followed_views.end() ||
        !desk_holds(
            [&](std::string_view name) { return frame.view(name); }, _project, current))
      return;
    _followed_views.emplace_back(current);
    const std::filesystem::path folder = view->file.parent_path().lexically_normal();
    const std::filesystem::path below = folder.lexically_relative(_root);
    if (!below.empty() && below != "." && *below.begin() != "..")
      reveal(frame.commands(), folder, below, true);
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

  // A desk's tree for a view outside its root shows that view's own files: from the top
  // of the repository the view is in, where the graph stops going up too, or outside one
  // from the view's folder. The root its app names holds none of them, so a project in
  // a repository of its own had the app's tree to look at, and tree show refused its
  // files. Once a bind, which puts the root its params name back.
  void root_outside(VP::Cook &frame) {
    if (!_project || std::exchange(_asked_root, true))
      return;
    const VP::View *const view = frame.view(
        *_project == start_project ? std::string_view() : std::string_view(*_project));
    if (!view)
      return;
    const std::filesystem::path folder = view->file.parent_path().lexically_normal();
    const std::filesystem::path below = folder.lexically_relative(_root);
    if (!below.empty() && *below.begin() != "..")
      return;
    _root = repository_top(frame.files(), folder).value_or(folder);
    _outside = true;
    *_tabs = {{.label = std::format("{}/", _root.filename().string()), .current = true}};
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
      for (const Entry &row : _rows)
        _widest = std::max(_widest, cells_of(row));
      _dirty = true;
    }
    if (!std::exchange(_checked, true)) {
      check(frame);
      _checked_open = _open;
    }
  }

  // Once a bind, a root that shows nothing, and a folder the open param names anew that
  // no row shows, are named, as a param set by hand may misspell one (A02); not a root
  // found for a view outside, as no param names it: a view no save wrote yet has a
  // folder with nothing in it, or none. One it named
  // at the check before, or the tree opened itself, which a rename or a remove took
  // since, is no misspelling: a press on a folder's row, or tree show, sets the param
  // without it.
  void check(VP::Cook &frame) const {
    if (_rows.empty() && !_outside)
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
  // the last; across, as many columns as fit of those the widest row takes. The first
  // starts on the rows' grid, so they line up with an editor's and a terminal's beside.
  void scroll(VP::Cook &frame) {
    const VP_VIEW::Rect &area = *_area;
    const glm::uvec2 room(2 * edge_room + Scroll::width);
    const glm::uvec2 cell = _font->font.cell;
    const std::int32_t top = area.offset.y + edge_room;
    const std::int32_t sunk = VP_VIEW::row_on_grid(top, cell.y) - top;
    *_place = {.offset = area.offset + glm::ivec2(edge_room, edge_room + sunk),
               .extent = glm::max(area.extent, room) - room};
    _place->extent.y -= std::min(_place->extent.y, static_cast<std::uint32_t>(sunk));
    const std::size_t fit =
        cell.y == 0 ? 0 : std::min(_place->extent.y / cell.y, VP_VIEW::list_rows);
    const std::size_t across = cell.x == 0 ? 0 : _place->extent.x / cell.x;
    _scroll.fit(_rows.size(), fit, _rows.size() - std::min(_rows.size(), fit));
    _columns.fit(_widest, across, _widest - std::min(_widest, across));
    reveal(fit, across);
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
  // pointer then moves until the press lets go. A press elsewhere in the area is the
  // tree's, and a right press is a row's.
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
        } else if (!_scroll.press(_pointer, _scroll.track(area)) &&
                   !_columns.press(_pointer, _columns.track(area)) &&
                   VP_VIEW::contains(area, _pointer)) {
          press(frame, event.presses);
        }
      } else if (event.kind == VP::Event::Kind::button && event.name == "right" &&
                 event.down) {
        context(frame);
      } else if (event.kind == VP::Event::Kind::key && event.name == "shift") {
        _sideways = event.down;
      } else if (event.kind == VP::Event::Kind::focus && !event.down) {
        _sideways = false; // let go while the window had no focus, which no event says
      }
  }

  // A press in the area hands the tree the keys. On a row it selects the row, and on a
  // folder sends the line that opens or shuts it; the second press of a double click on
  // a file opens it, while a folder's has done its part at the first.
  void press(VP::Cook &frame, std::uint32_t presses) {
    take_keys(frame);
    const std::optional<std::size_t> at = row_at(_pointer);
    if (!at)
      return;
    const Entry &row = _drawn[*at];
    if (presses == 1)
      select(row);
    if (presses == 1 && row.folder)
      hand_on(frame, toggled(row));
    else if (presses == 2 && !row.folder)
      hand_on(frame, opened(row));
  }

  // A right press on a row selects it, so the row the menu acts on stays lit, and opens
  // the menu menu.ini gives a file or a folder of the tree, by its whole path, which the
  // menus give the terminal from its prompt's folder.
  void context(VP::Cook &frame) {
    const std::optional<std::size_t> at = row_at(_pointer);
    if (!at)
      return;
    const Entry &row = _drawn[*at];
    select(row);
    frame.commands().send(std::format("menu {} for {}",
                                      row.folder ? "tree-folder" : "tree-file",
                                      VP::quoted(whole_of(row).generic_string())));
  }

  // The row at a point among those the list drew last, as it stacks them from its
  // place's top, a cell tall each, so a press in the frame the rows are listed anew acts
  // on the row it landed on; none past the last or outside the place.
  std::optional<std::size_t> row_at(glm::vec2 point) const {
    const std::uint32_t tall = _font->font.cell.y;
    if (tall == 0 || !VP_VIEW::contains(*_place, point))
      return std::nullopt;
    const auto down = static_cast<std::size_t>(
        (point.y - static_cast<float>(_place->offset.y)) / static_cast<float>(tall));
    if (down >= _drawn.size())
      return std::nullopt;
    return down;
  }

  // Keys while the tree has them: up and down select the row above or below, from the
  // first in view while none is selected; escape lets go of the selection and of the
  // keys, as the graph's does; the rest act on the row selected.
  void key(VP::Cook &frame, std::string_view key) {
    const std::optional<std::size_t> at = selected_at();
    if (key == "escape") {
      _selected.clear();
      _dirty = true;
      frame.commands().send(std::format("{}: focus", _view));
    } else if ((key == "up" || key == "down") && !_rows.empty()) {
      if (!at)
        go_to(std::min(_first, _rows.size() - 1));
      else if (key == "down" && *at + 1 < _rows.size())
        go_to(*at + 1);
      else if (key == "up" && *at > 0)
        go_to(*at - 1);
    } else if (at) {
      act(frame, *at, key);
    }
  }

  // Enter does what a press and a double click do; right opens a folder shut, or goes to
  // the first row in one open, and left shuts one open, or goes to the folder holding the
  // row; delete removes the row's file, or its folder with all it holds, into the trash
  // undo brings it back from, as the graph's delete does.
  void act(VP::Cook &frame, std::size_t at, std::string_view key) {
    const Entry &row = _rows[at];
    const bool open = is_open(row);
    const bool inside = at + 1 < _rows.size() && _rows[at + 1].depth > row.depth;
    if (key == "enter")
      hand_on(frame, row.folder ? toggled(row) : opened(row));
    else if ((key == "right" && row.folder && !open) || (key == "left" && open))
      hand_on(frame, toggled(row));
    else if (key == "right" && open && inside)
      go_to(at + 1);
    else if (key == "left" && row.depth > 0)
      go_to(holder_of(at));
    else if (key == "delete")
      hand_on(frame,
              std::format("remove {}{}",
                          row.folder ? "force " : "",
                          VP::quoted(whole_of(row).generic_string())));
  }

  // The row of the folder holding a row: the nearest above it a level up.
  std::size_t holder_of(std::size_t at) const {
    std::size_t holder = at;
    while (holder > 0 && _rows[holder].depth >= _rows[at].depth)
      --holder;
    return holder;
  }

  // The row selected among those listed; none while none is, or it is listed no more.
  std::optional<std::size_t> selected_at() const {
    if (_selected.empty())
      return std::nullopt;
    for (std::size_t at = 0; at < _rows.size(); ++at)
      if (whole_of(_rows[at]) == _selected)
        return at;
    return std::nullopt;
  }

  void select(const Entry &row) {
    _selected = whole_of(row);
    _dirty = true;
  }

  // A row a key selects, brought into view as tree show brings one.
  void go_to(std::size_t at) {
    select(_rows[at]);
    _revealing = _rows[at].path;
    _revealing_listed = false;
  }

  // The keys come here once a press lands in the tree, as the graph takes them.
  void take_keys(VP::Cook &frame) const {
    if (_typed && _typed->focus != _name)
      frame.commands().send(std::format("{}: focus {}", _view, _name));
  }

  // The row tree show asked for, or a key selected, in view once the rows list it and a
  // row fits, as its panel shown again gives the area room: down, and across only where
  // its name starts out of view, as a deep row in a narrow tree does, then as far as its
  // name shows, from its start where it fits no more. A row whose name starts in view
  // leaves the columns be, so the top's names keep their first letters.
  void reveal(std::size_t fit, std::size_t across) {
    if (_revealing.empty() || fit == 0)
      return;
    const auto row = std::ranges::find(_rows, _revealing, &Entry::path);
    if (row == _rows.end())
      return;
    _scroll.show(static_cast<std::size_t>(row - _rows.begin()));
    const std::size_t start = margin_cells + row->depth * level_cells + shut_mark.size();
    if (start < _columns.first() || start >= _columns.first() + across)
      _columns.show(cells_of(*row) - 1);
    _columns.show(start);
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

  // The file the editor of its desk in focus shows, or the one of them in focus last, or
  // with neither the last of the chain it is handed, its desk's, selected as it changes;
  // none without editors. The chain holds the editors of the desks before its own too,
  // whose files a press on its rows would act on.
  void light() {
    if (!_editors || _editors->empty())
      return;
    const auto named = [&](std::string_view name) -> const VP_VIEW::Editor * {
      const auto found =
          std::ranges::find_if(*_editors, [&](const VP_VIEW::Editor *editor) {
            return editor->name() == name && editor->project() == _project;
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
    _selected = std::filesystem::path(_shown).lexically_normal();
    _dirty = true;
  }

  // Only as they change, so a frame allocates nothing for them (CPP10).
  void hand_rows() {
    VP_VIEW::Items items;
    const std::size_t last = std::min(_rows.size(), _first + _fit);
    _drawn.clear();
    for (std::size_t at = _first; at < last; ++at) {
      items.push_back(item_of(_rows[at]));
      _drawn.push_back(_rows[at]);
    }
    if (items != *_items)
      *_items = std::move(items);
  }

  // A row as the list shows it: past the margin, two blanks a level, its mark and its
  // name, but the columns scrolled past, in its kind's role, a folder's warm or muted
  // when hidden, current while selected, and within it while the folder selected holds
  // it, so what a selection takes in reads at a glance; one git marks in the mark's role,
  // its letter after it, as M for changed. A row scrolled past whole keeps a blank, as a
  // list draws an Item with no label as a rule.
  VP_VIEW::Item item_of(const Entry &row) const {
    const std::filesystem::path whole = whole_of(row);
    const std::filesystem::path below = whole.lexically_relative(_selected);
    const VP_VIEW::GitMark git =
        _git ? _git->of(whole.generic_string()) : VP_VIEW::GitMark::none;
    const std::string_view name = name_of(row.path);
    const std::string_view mark = !row.folder    ? file_mark
                                  : is_open(row) ? open_mark
                                                 : shut_mark;
    const std::uint32_t hidden = VP_VIEW::role("hidden");
    std::string label =
        std::format("{}{}{}{}",
                    std::string(margin_cells + row.depth * level_cells, ' '),
                    mark,
                    name,
                    row.folder ? "/" : "");
    if (git != VP_VIEW::GitMark::none)
      label.append(1, ' ').append(1, VP_VIEW::git_letter(git));
    return {.label = label.size() > _left ? label.substr(_left) : std::string(1, ' '),
            .current = whole == _selected,
            .within = !below.empty() && below != "." && *below.begin() != "..",
            .role = git != VP_VIEW::GitMark::none ? VP_VIEW::git_role(git)
                    : !row.folder                 ? file_role(name)
                    : name.starts_with('.')       ? hidden
                                                  : VP_VIEW::role("folder")};
  }

  std::filesystem::path whole_of(const Entry &row) const {
    return (_root / row.path).lexically_normal();
  }

  // Open as the line it sent last asks, so a key held over a frame does not shut what
  // its first press opened.
  bool is_open(const Entry &row) const {
    return row.folder && std::ranges::binary_search(open_now(), row.path);
  }

  // The open folders as the line it sent last asks, till the param set comes back as a
  // bind, so a second press or reveal in a frame adds to the first; before a bind's first
  // listing, the param's; else the listing's.
  const std::vector<std::string> &open_now() const {
    return _asked_open ? *_asked_open : _listed_at ? _listed_open : _open;
  }

  // Open, whose owner hands the file to the editor holding it, or to the preview of an
  // image, so a file shows in one tab (V06).
  std::string opened(const Entry &row) const {
    return std::format("open {}", VP::quoted(whole_of(row).generic_string()));
  }

  // The line that opens a folder shut, or shuts one open with every folder in it, so the
  // param names only folders that show; with none left, the param goes. It asks for
  // those, as it is sent.
  std::string toggled(const Entry &row) {
    const bool open = is_open(row);
    std::vector<std::string> folders;
    const std::string inside = row.path + '/';
    for (const std::string &folder : open_now())
      if (!open || (folder != row.path && !folder.starts_with(inside)))
        folders.push_back(folder);
    if (!open)
      folders.insert(std::ranges::upper_bound(folders, row.path), row.path);
    _asked_open = folders;
    const std::string named = VP::quoted(joined_names(folders));
    return folders.empty()
               ? std::format("{}: param unset {} {}", _view, _name, open_param)
               : std::format("{}: param set {} {} {}", _view, _name, open_param, named);
  }

  std::filesystem::path _root;
  bool _asked_root = false; // whether its desk's view was looked for outside the root
  bool _outside = false;    // and found there, so the root is that view's, no param's
  VP_VIEW::Items *_tabs = nullptr;
  std::vector<std::string> _open; // as the param names them, sorted
  VP::Command _show;
  const VP_VIEW::Trees *_before = nullptr; // a connection's; none for none
  VP_VIEW::Trees *_trees = nullptr;        // those, then itself
  bool _head = false;                      // it answers tree show for all of them
  std::string _last_tree; // the tree in focus last, by name, which tree show acts on
  std::string _name;      // as a line names the node
  std::string _view;      // the one it runs in, where its lines go
  std::optional<std::string> _project; // the view its desk is for; none for none
  std::string _kind; // of the panel its app shows it in, as its kind param names it
  // The view current as it followed it last, none before its first frame, as the start
  // view's name is empty; and each it showed in this run.
  std::optional<std::string> _followed;
  std::vector<std::string> _followed_views;
  const VP_VIEW::Rect *_area = nullptr;
  const VP_VIEW::Metrics *_font = nullptr;
  const VP_VIEW::Editors *_editors = nullptr; // a connection's; none for none
  const VP_VIEW::Typed *_typed = nullptr;     // a connection's; none for none
  const VP_VIEW::GitStatus *_git = nullptr;   // a connection's; none for none
  std::optional<std::uint64_t> _git_seen;     // its readings the rows showed so far
  VP_VIEW::Items *_items = nullptr;           // the rows in view, for the list
  VP_VIEW::Rect *_place = nullptr;            // where the list shows them
  VP::Upload<VP_VIEW::Rect> _thumbs;          // the bars', while they show
  // The rows, and the open folders that show, sorted, as last listed, the frame it was
  // listed in, none before a bind's first, whether those the param names were checked
  // since the bind, and those it named at the check, sorted; the listing under way, kept
  // so a listing allocates less.
  std::vector<Entry> _rows;
  std::vector<Entry> _drawn; // those in view as it handed them on, which a press lands on
  std::size_t _widest = 0;   // cells
  std::vector<std::string> _listed_open;
  std::optional<std::uint64_t> _listed_at;
  // The open folders a reveal's param set line asks for, sorted, till a bind; none for
  // none sent since.
  std::optional<std::vector<std::string>> _asked_open;
  bool _checked = false;
  std::vector<std::string> _checked_open;
  std::vector<Entry> _listing;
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
  // The editor in focus last, the file it shows, as it gave it, and the row selected,
  // whole: that file, a row pressed or a key went to, or what tree show asked for, until
  // another; none once escape let go of it. Whether the rows handed on differ from what
  // they would be now.
  std::string _last;
  std::string _shown;
  std::filesystem::path _selected;
  // The row tree show asked for, or a key selected, by its path from the root, until it
  // shows or is given up, and whether a listing came since the ask.
  std::string _revealing;
  bool _revealing_listed = false;
  bool _dirty = true;
};

} // namespace

VP_OPERATOR(Folders);
