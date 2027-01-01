#pragma once

#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/PanZoom.h"
#include "shared/Paths.h"
#include "Boxes.h"
#include "Code.h"
#include "Layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: what the boxes show under their
// rows, past the divider, as the graph's previews param names it.
namespace {

// "For now we see through a glass, darkly; but then face to face: now I know in part; but
// then shall I know even as also I am known." 1 Corinthians 13:12

// Whether a port makes an image a box can show; a depth is none, as it is no picture.
bool pictured(const VP::NodePort &port) {
  return port.kind == "image" && port.writes && port.holds != "DepthWrite";
}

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

// A file's rows a box shows under its own, and the file they were read from, opened as
// the graph cooks, and its version then, so they are read again once it changed on disk.
struct Previewed {
  std::vector<CodeRow> rows;
  VP::File file;
  std::uint64_t version = 0;
};

// How near a box's image shows, and which part of it (5c): at zoom 1 all that fills the
// box, nearer a part of that, from its top left, as fractions of it, so the same part
// shows as the box changes size, and no edge of the image shows.
struct Look {
  static constexpr float nearest = 16.0f;
  float zoom = 1.0f;
  glm::vec2 from{};
  // Up, a positive turn, zooms in about a point of the box, as a fraction of it, which
  // stays over the same place of the image, as the graph's wheel does (RV09).
  void wheel(float turn, glm::vec2 about) {
    const glm::vec2 under = from + about / zoom;
    zoom = std::clamp(zoom * std::pow(PanZoom::step, turn), 1.0f, nearest);
    from = under - about / zoom;
    keep();
  }
  // The image goes as far as the pointer went, as a fraction of the box.
  void drag(glm::vec2 by) {
    from -= by / zoom;
    keep();
  }
  void keep() {
    const float most = 1.0f - 1.0f / zoom;
    from = {std::clamp(from.x, 0.0f, most), std::clamp(from.y, 0.0f, most)};
  }
};

// The moves of the frame before, of a node's folder or of a file, as rename and remove
// make them, and where each leaves a path or a node of the view.
class Carried {
public:
  Carried(std::span<const VP::Moved> moves, std::filesystem::path top)
      : _moves(moves), _top(std::move(top)) {}

  // A path from the view's folder: where it went, the same where no move was of it, and
  // empty where it was deleted, or went out of the folder it was in.
  std::filesystem::path path(std::filesystem::path at) const {
    for (const VP::Moved &moved : _moves)
      if (!at.empty())
        at = after(moved, at);
    return at;
  }

  // A node by its folder's path, dotted (RV08), or empty, gone; the top node stays.
  std::string node(std::string_view name) const {
    if (name == VP::top_node)
      return std::string(name);
    std::string went;
    for (const std::filesystem::path &part : path(VP::path_of(name)))
      went.append(went.empty() ? "" : ".").append(part.string());
    return went;
  }

private:
  std::filesystem::path after(const VP::Moved &moved,
                              const std::filesystem::path &path) const {
    const auto inside = [&](const std::string &file) {
      return std::filesystem::path(file).lexically_normal().lexically_relative(_top);
    };
    const auto outside = [](const std::filesystem::path &at) {
      return at.empty() || at == "." || *at.begin() == "..";
    };
    const std::filesystem::path from = inside(moved.from);
    if (from.empty() || from == "." || from.filename() == "..")
      return path; // of the view's own folder, or of one holding it
    const auto [left, rest] = std::ranges::mismatch(from, path);
    if (left != from.end())
      return path;
    std::filesystem::path went =
        moved.to.empty() ? std::filesystem::path() : inside(moved.to);
    if (went.empty() || (outside(went) && !outside(path)))
      return {};
    for (auto part = rest; part != path.end(); ++part)
      went /= *part;
    return went;
  }

  std::span<const VP::Moved> _moves;
  std::filesystem::path _top;
};

// What the previews param names, parted by the view the graph shows, so what was asked
// for in one view waits while a view inside it shows, and is not looked for there.
struct Previews {
  std::string view;              // the name its entries go by; none for the desk's own
  std::vector<std::string> here; // without it
  std::vector<std::string> elsewhere;
};

Previews parted(std::span<const std::string> named, std::string_view view) {
  Previews parts{.view = std::string(view), .here = {}, .elsewhere = {}};
  for (const std::string &each : named)
    if (const auto [of, entry] = view_entry(each); of == view)
      parts.here.emplace_back(entry);
    else
      parts.elsewhere.push_back(each);
  return parts;
}

// The entries as the param holds them.
std::vector<std::string> whole(const Previews &previews) {
  std::vector<std::string> named = previews.elsewhere;
  for (const std::string &entry : previews.here)
    named.push_back(previews.view.empty()
                        ? entry
                        : std::format("{}{}{}", previews.view, range_mark, entry));
  return named;
}

// The one owner of what the previews param names, an entry each: an image by node.port,
// or a file by its path from the view's folder, in it or not, and its range. A box shows
// the first it holds, a file's own box that file. Each that says whether the boxes are to
// be laid out again says so as a box showing one, or no longer, grows or shrinks for it.
class Panes {
public:
  Previews previews() const {
    return {.view = _view, .here = _entries, .elsewhere = _elsewhere};
  }

  // The view the graph shows, by the name its entries go by.
  bool show(std::string_view view) {
    return view != _view && take(parted(whole(previews()), view));
  }

  bool name(std::span<const std::string> named) {
    return take(parted(named, _view));
  }

  // The entries, and the node each is of, which each box asks every frame; how an image
  // no longer asked for looked goes, so one asked for again fills its box whole. Whether
  // the boxes are to be laid out again.
  bool take(Previews previews) {
    _view = std::move(previews.view);
    _elsewhere = std::move(previews.elsewhere);
    if (previews.here == _entries)
      return false;
    _entries = std::move(previews.here);
    _nodes.clear();
    for (const std::string &entry : _entries)
      _nodes.push_back(entry_node(entry));
    _own.assign(_entries.size(), {});
    std::erase_if(_looks, [&](const auto &kept) { return !named(kept.first); });
    return true;
  }

  // The node that lends a lone .vert or .frag the stage it lacks, so a box asked to show
  // that file given no range draws it alone; none for none, and the box shows the file's
  // rows, as for any file. Whether the boxes are to be laid out again.
  bool lend(std::string stand_ins) {
    if (stand_ins == _stand_ins)
      return false;
    _stand_ins = std::move(stand_ins);
    return true;
  }

  // The boxes were built anew, as a change of the view's files does, so each file is read
  // anew: of a view, whose nodes' lone stages are drawn alone, or with none of a folder,
  // whose boxes are named from it, not from the view the entries are of, so only a file's
  // own box shows one.
  void built(const VP::View *view) {
    _of_view = view != nullptr;
    _code.clear();
    _refused.clear();
    _lone = view ? lone_stages(*view) : std::vector<std::string>();
  }

  // The images the nodes of the view shown make, read again only as its ports change.
  // Whether the boxes are to be laid out again.
  bool follow_made(std::span<const VP::NodePort> ports) {
    if (ports.data() == _made_from)
      return false;
    _made_from = ports.data();
    _made.clear();
    for (const VP::NodePort &port : ports)
      if (pictured(port))
        _made.push_back(std::format("{}.{}", port.node, port.name));
    return true;
  }

  bool makes(std::string_view image) const {
    return std::ranges::find(_made, image) != _made.end();
  }

  // The rows of each file an entry names, read once it is asked and again once it changed
  // on disk, as the editor colours them, but a lone stage drawn alone; those no longer
  // named go, as does why one drawn alone drew nothing. The file is opened as the graph
  // cooks, as only then the view it shows names its folder, so the file port watches it,
  // and an edit that builds nothing shows too. One that cannot be read shows none, its
  // cause logged once, not at each read again (RC04). Whether the boxes are to be laid
  // out again, for as many rows as a file has.
  bool follow_code(VP::Cook &frame, std::string_view shown) {
    std::erase_if(_code, [&](const auto &kept) { return !named(kept.first); });
    std::erase_if(_unread, [&](const std::string &kept) { return !named(kept); });
    std::erase_if(_refused, [&](const auto &kept) {
      return !named(kept.first) || !drawn_alone(kept.first);
    });
    bool any = false;
    for (const std::string &entry : _entries) {
      if (!of_file(entry) || drawn_alone(entry))
        continue;
      try {
        read(frame, shown, entry, any);
      } catch (const std::runtime_error &failure) {
        if (_unread.insert(entry).second)
          frame.log(VP::Level::error, failure.what());
      }
    }
    return any;
  }

  // The entries as the moves leave them: a file where it went, an image the moved node's,
  // and how an image looked stays with it. One deleted, or moved out of the view's
  // folder, goes, so nothing reads a file that is no more, nor keeps a pane for it. None
  // when no entry changed, as each move is read twice, the second finding them moved
  // already.
  std::optional<Previews> follow(const Carried &carried) {
    std::vector<std::string> entries;
    for (const std::string &entry : _entries) {
      std::string after;
      if (!of_file(entry)) {
        const std::string_view node = VP::port_node(entry);
        if (const std::string moved = carried.node(node); !moved.empty())
          after = std::format("{}{}", moved, std::string_view(entry).substr(node.size()));
      } else {
        const auto [file, range] = file_entry(entry);
        if (const std::filesystem::path path =
                carried.path(std::filesystem::path(file).lexically_normal());
            !path.empty())
          after = range ? std::format("{}{}{}", entry_path(path), range_mark, *range)
                        : entry_path(path);
      }
      if (after != entry)
        if (auto look = _looks.extract(entry); look && !after.empty()) {
          look.key() = after;
          _looks.insert(std::move(look));
        }
      if (!after.empty())
        entries.push_back(std::move(after));
    }
    if (entries == _entries)
      return std::nullopt;
    return Previews{.view = _view, .here = std::move(entries), .elsewhere = _elsewhere};
  }

  // What a box shows, one entry a box: of a file's own box, the first of a file it opens;
  // of a node's, the first that names it or a node inside it, an image while a node makes
  // it, or a file, so a box holding two nodes asked for at their own level shows one of
  // them; none for none, a view's box, or a folder's. It allocates nothing, as each box
  // asks every frame.
  const std::string *entry_in(const Box &box) const {
    const bool of_node = _of_view && !box.view;
    for (std::size_t each = 0; each < _entries.size(); ++each)
      if (_own[each] == box.name || (of_node && VP::within(_nodes[each], box.name) &&
                                     (of_file(_entries[each]) || makes(_entries[each]))))
        return &_entries[each];
    return nullptr;
  }

  // The image a box shows, of what entry_in finds: an image, or a lone stage it draws
  // alone; none for none, or a file whose rows it shows.
  const std::string *image_in(const Box &box) const {
    const std::string *const entry = entry_in(box);
    return entry && (!of_file(*entry) || drawn_alone(*entry)) ? entry : nullptr;
  }

  // The rows a box shows behind its own, of what entry_in finds: a file's, or for a lone
  // stage drawn alone, why it drew nothing, in the image's place; none for none, or an
  // image.
  const std::vector<CodeRow> *code_in(const Box &box) const {
    const std::string *const entry = entry_in(box);
    if (!entry || !of_file(*entry))
      return nullptr;
    if (drawn_alone(*entry)) {
      const auto refused = _refused.find(*entry);
      return refused == _refused.end() ? nullptr : &refused->second.rows;
    }
    const auto code = _code.find(*entry);
    return code == _code.end() ? nullptr : &code->second.rows;
  }

  // The node an entry entry_in found is of.
  std::string_view node_of(const std::string &entry) const {
    return _nodes[static_cast<std::size_t>(&entry - _entries.data())];
  }

  // Whether an entry is a lone .vert or .frag given no range, which its box draws alone,
  // the stage it lacks lent it; with none to lend it, its rows show, as any file's.
  bool drawn_alone(std::string_view entry) const {
    if (_stand_ins.empty() || !of_file(entry))
      return false;
    const auto [file, rows] = file_entry(entry);
    return !rows && std::ranges::find(_lone, file) != _lone.end();
  }

  // What each box shows, as entry_in finds it, for the layout to make room for: an image,
  // or a file's rows, as many as its range names, or preview_rows from its first, as few
  // as it has once read, none for one that could not be, and as few as code_most. The
  // files' own boxes are found first, by the folder of the view the entries are of.
  std::span<const Shows> shows(const Boxes &boxes, const std::filesystem::path &folder) {
    for (std::size_t each = 0; each < _entries.size(); ++each) {
      const std::size_t own =
          of_file(_entries[each]) && !folder.empty()
              ? box_of_file(boxes, folder / file_entry(_entries[each]).first)
              : no_box;
      _own[each] = own == no_box ? std::string() : boxes.boxes[own].name;
    }
    _shows.assign(boxes.boxes.size(), {});
    for (std::size_t at = 0; at < boxes.boxes.size(); ++at) {
      const std::string *const entry = entry_in(boxes.boxes[at]);
      if (!entry)
        continue;
      if (!of_file(*entry) || drawn_alone(*entry)) {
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
      const auto code = _code.find(*entry);
      if (code != _code.end())
        rows = std::min(rows, code->second.rows.size());
      _shows[at].code = std::min(rows, code_most);
      if (code != _code.end() && !boxes.boxes[at].opens.empty())
        for (const CodeRow &row : std::span(code->second.rows).first(_shows[at].code))
          _shows[at].columns = std::max(_shows[at].columns, row.text.size());
    }
    return _shows;
  }

  // The image a lone stage draws alone into, at its box's size, scaled down whole while
  // that is more than the window, which the engine draws after its view's work: none
  // while it waits, and none while refused, its cause then the rows its box shows
  // instead, columns wide, said once (A02).
  std::optional<std::uint32_t> alone(VP::Cook &frame,
                                     std::string_view shown,
                                     const std::string &entry,
                                     glm::uvec2 room,
                                     std::size_t columns) {
    const glm::vec2 window(frame.resolution());
    const glm::vec2 extent(room);
    const float scale =
        window.x == 0.0f || window.y == 0.0f || extent.x == 0.0f || extent.y == 0.0f
            ? 0.0f
            : std::min({1.0f, window.x / extent.x, window.y / extent.y});
    const VP::Alone alone = frame.preview_alone(shown,
                                                node_of_file(file_entry(entry).first),
                                                glm::uvec2(glm::floor(extent * scale)),
                                                _stand_ins);
    const auto kept = _refused.find(entry);
    if (alone.refused.empty()) {
      if (kept != _refused.end())
        _refused.erase(kept);
      return alone.image;
    }
    if (kept == _refused.end() || kept->second.why != alone.refused) {
      frame.log(VP::Level::warn, std::format("{}: {}", entry, alone.refused));
      _refused.insert_or_assign(entry,
                                Refusal{.why = std::string(alone.refused),
                                        .columns = columns,
                                        .rows = refusal_rows(alone.refused, columns)});
    } else if (kept->second.columns != columns) {
      kept->second.columns = columns;
      kept->second.rows = refusal_rows(alone.refused, columns);
    }
    return std::nullopt;
  }

  // How an image looks, which fills its box whole until it is moved.
  Look seen(const std::string &entry) const {
    const auto look = _looks.find(entry);
    return look == _looks.end() ? Look{} : look->second;
  }

  Look &look(const std::string &entry) {
    return _looks[entry];
  }

  void fill(const std::string &entry) {
    _looks.erase(entry);
  }

private:
  // Why a lone stage drawn alone draws nothing, with the rows its box shows in the
  // image's place, laid out columns wide.
  struct Refusal {
    std::string why;
    std::size_t columns = 0;
    std::vector<CodeRow> rows;
  };

  static bool of_file(std::string_view entry) {
    return entry.find('/') != std::string_view::npos;
  }

  bool named(const std::string &entry) const {
    return std::ranges::find(_entries, entry) != _entries.end();
  }

  // The rows of an entry's file, unless they stand and it did not change since; anew says
  // they changed. Throws naming a file that cannot be read.
  void
  read(VP::Cook &frame, std::string_view shown, const std::string &entry, bool &anew) {
    const auto [file, rows] = file_entry(entry);
    const VP::View *const view = frame.view(shown);
    if (!view)
      throw std::runtime_error(std::format("{}: no view shows to read it from", file));
    const std::filesystem::path path =
        (std::filesystem::absolute(view->file.parent_path()) / file).lexically_normal();
    const VP::File opened = frame.file(path.string());
    const std::uint64_t version = frame.files().version(opened);
    if (const auto kept = _code.find(entry); kept != _code.end() &&
                                             kept->second.file.index == opened.index &&
                                             kept->second.version == version)
      return;
    Previewed &code = _code[entry];
    code = {.file = opened, .version = version};
    anew = true;
    const std::string_view text = frame.files().text(opened);
    if (text.empty() && !listed_file(frame.files(), path))
      throw std::runtime_error(std::format("{}: cannot be read", path.string()));
    code.rows =
        code_rows(text, file, rows ? std::optional(range_of(*rows)) : std::nullopt);
    _unread.erase(entry);
  }

  std::string _view; // the name the view shown goes by, none for the desk's own
  std::vector<std::string> _entries;   // of the view shown
  std::vector<std::string> _elsewhere; // of another, as the param holds them
  std::vector<std::string> _nodes;     // the node each of the view shown is of
  std::vector<std::string> _own;       // the file's own box each shows in; empty for none
  std::string _stand_ins;
  bool _of_view = false;
  // The images the nodes of the view shown make, by node.port, and the ports they were
  // read from.
  std::vector<std::string> _made;
  const void *_made_from = nullptr;
  std::map<std::string, Previewed, std::less<>> _code; // by entry
  std::set<std::string, std::less<>>
      _unread; // entries whose file could not be, said once
  // The files of the view shown that are their node's one draw stage, a .vert or a .frag
  // alone, by their path from the view's folder, as an entry names a file.
  std::vector<std::string> _lone;
  std::map<std::string, Refusal, std::less<>> _refused; // by entry
  std::vector<Shows> _shows; // by box, kept so a lay-out allocates nothing
  // How each image a box showed looks, by entry, as control with the wheel or a drag left
  // it.
  std::map<std::string, Look, std::less<>> _looks;
};

} // namespace
