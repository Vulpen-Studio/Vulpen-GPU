#pragma once

#include "runtime/Operator.h"
#include "Arranged.h"
#include "Boxes.h"
#include "Layout.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Only Graph.h includes this header, so what it holds stays in the unnamed namespace of
// the one file that builds the part, as the class does: the boxes a person placed and
// made larger, the .ini that keeps them, and the steps control with z takes back.
namespace {

// "Remember the former things of old: for I am God, and there is none else; I am God, and
// there is none like me," Isaiah 46:9

// The changes control with z takes back, a drag, a pull or an arrow's step each, as far
// back as undo_room of them, so memory stays bounded (A03).
constexpr std::size_t undo_room = 100;

// What was arranged before a change, or after one taken back, with how many lines undo
// could take back then (CommandPort::done), so control with z takes back whichever of
// the boxes' change and a line came last.
struct Placing {
  Arranged arranged;
  std::size_t lines = 0;
};

// What was arranged before each change, and after each change taken back, which control
// with shift and z does again, the newest last; one an .ini.
struct History {
  std::vector<Placing> undone;
  std::vector<Placing> redone;
};

// A box a drag on a corner pulls, as it was when the corner was pressed: its place, from
// the graph's top left, its size, the least it may be and the size its rows need; and
// where its rows end over a preview, and how tall they and the preview are as they start,
// for a box showing one.
struct Pulled {
  std::size_t box = 0;
  glm::ivec2 at{};
  glm::ivec2 extent{};
  glm::ivec2 least{};
  glm::ivec2 natural{};
  std::int32_t split = 0;
  std::int32_t split_natural = 0;
  std::int32_t rows_natural = 0;
  std::int32_t preview_natural = 0;
  bool divided = false;
};

// The one owner of what a person arranged: a change is remembered before it is made, and
// saved once it is done. Boxes are named, so what is kept outlasts the boxes shown.
class Places {
public:
  const Arranged &arranged() const {
    return _arranged;
  }

  // The file keeping what is arranged, or none, for a view without a folder.
  const std::string &ini() const {
    return _ini;
  }

  // What the boxes shown keep in an .ini: a view's, beside its manifest, or a folder's,
  // at the top of its repository, as `.vulpen/` there, which every folder of the
  // repository shares, its boxes named by their paths; read again as what shows moves to
  // another, and whether it did. An .ini that holds a mistake is named in the log and
  // kept as it is, so no save writes over what a person typed; the graph then lays the
  // boxes out from the graph alone.
  bool read(VP::Cook &frame, const std::filesystem::path &beside) {
    const std::filesystem::path folder = beside.empty() ? beside : beside / kept_folder;
    std::string ini = folder.empty() ? std::string() : (folder / kept_file).string();
    if (ini == _ini)
      return false;
    _ini = std::move(ini);
    _arranged = {};
    _refused = false;
    const std::vector<std::string> kept =
        folder.empty() ? std::vector<std::string>{} : frame.files().list(folder.string());
    if (std::ranges::find(kept, kept_file) == kept.end())
      return true;
    try {
      _arranged = arranged_of(frame.files().read(_ini));
    } catch (const std::runtime_error &mistake) {
      _refused = true;
      frame.log(VP::Level::error,
                std::format("{}; the graph lays the boxes out from the graph alone, and "
                            "keeps the file as it is",
                            mistake.what()));
    }
    return true;
  }

  // What another graph saved of the file, and whether it was taken: not one with a
  // mistake, which the graph that saved it refused too. The steps on the file go, since
  // taking one back would take back what the other graph moved too.
  bool take(std::string_view text) {
    try {
      _arranged = arranged_of(text);
    } catch (const std::runtime_error &) {
      return false;
    }
    _histories.erase(_ini);
    return true;
  }

  // A rename of the frame before, of a node's folder or of a file in one, renames its box
  // and the boxes inside it (RV08), so where a person put them stays theirs, and the file
  // keeps that: a node by its name, a file as node/file, the view's own as /file.
  void follow(VP::FilePort &files) {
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
      const std::optional<std::filesystem::path> from = VP::below(moved.from, top);
      const std::optional<std::filesystem::path> to = VP::below(moved.to, top);
      if (moved.to.empty() || !from || !to)
        continue;
      for (const bool file : {false, true})
        any = renamed(_arranged, key(*from, file), key(*to, file)) || any;
    }
    if (any)
      keep(files);
  }

  // Before a change of where the boxes are, with the lines undo could take back: the
  // history of the .ini keeps what was arranged, and what was taken back goes, as an
  // editor's redo does.
  void remember(std::size_t lines) {
    History &history = _histories[_ini];
    history.undone.push_back({_arranged, lines});
    if (history.undone.size() > undo_room)
      history.undone.erase(history.undone.begin());
    history.redone.clear();
  }

  // Whether a line a person ran came after the last change, or with again before the
  // change taken back last, so undo, or redo, is that line's.
  bool line_last(bool again, std::size_t lines) {
    const History &history = _histories[_ini];
    const std::vector<Placing> &from = again ? history.redone : history.undone;
    return again ? from.empty() || from.back().lines > lines
                 : lines > 0 && (from.empty() || from.back().lines < lines);
  }

  // What was arranged before the last change, or with again the change taken back last;
  // whether there was one.
  bool take_back(bool again, std::size_t lines) {
    History &history = _histories[_ini];
    std::vector<Placing> &from = again ? history.redone : history.undone;
    std::vector<Placing> &to = again ? history.undone : history.redone;
    if (from.empty())
      return false;
    to.push_back({std::exchange(_arranged, std::move(from.back().arranged)), lines});
    from.pop_back();
    return true;
  }

  // Every box where it shows now, unless it was placed already, so a box moved moves no
  // other.
  void hold(const Boxes &boxes, std::span<const Placed> placed) {
    for (std::size_t at = 0; at < placed.size(); ++at)
      _arranged.places.try_emplace(boxes.boxes[at].name, placed[at].at);
  }

  void put(const std::string &box, glm::ivec2 at) {
    _arranged.places.insert_or_assign(box, at);
  }

  // A box as large as its rows need keeps no size, so it grows with them.
  void size(const std::string &box, glm::ivec2 extent, glm::ivec2 natural) {
    if (extent == natural)
      _arranged.sizes.erase(box);
    else
      _arranged.sizes.insert_or_assign(box, extent);
  }

  // A box showing a preview, as a corner pulls it from one rect to another: a top corner
  // moves the top of its rows' part, a bottom one the bottom of its preview, so what lies
  // at the edge pulled grows, and of a box with no rows its preview alone. Its width is
  // its own, previewing or not, kept with its size; the heights of its rows and its
  // preview are kept apart, so the box is as it was once the preview goes. Each leaves
  // the .ini where it is as the box starts.
  void share(const std::string &box,
             const Pulled &pulled,
             glm::ivec2 from,
             glm::ivec2 end,
             bool top,
             glm::uvec2 cell) {
    const auto least = static_cast<std::int32_t>(preview_least * cell.y);
    const std::int32_t rows_least = least_of(cell).y;
    const std::int32_t total = end.y - from.y;
    const std::int32_t below = pulled.extent.y - pulled.split;
    const std::int32_t split = pulled.divided
                                   ? std::clamp(top ? total - below : pulled.split,
                                                rows_least,
                                                std::max(rows_least, total - least))
                                   : pulled.split;
    const auto sized = _arranged.sizes.find(box);
    size(box,
         {end.x - from.x,
          sized == _arranged.sizes.end() ? pulled.rows_natural : sized->second.y},
         {pulled.natural.x, pulled.rows_natural});
    if (const glm::ivec2 heights(split, total - split);
        heights == glm::ivec2(pulled.split_natural, pulled.preview_natural))
      _arranged.previews.erase(box);
    else
      _arranged.previews.insert_or_assign(box, heights);
  }

  // The boxes as nobody placed them, so the graph lays them out anew.
  void forget(const Boxes &boxes) {
    for (const Box &box : boxes.boxes) {
      _arranged.places.erase(box.name);
      _arranged.sizes.erase(box.name);
      _arranged.previews.erase(box.name);
    }
  }

  // A save the disk refuses is named in the log, and the graph goes on.
  void save(VP::Cook &frame) {
    try {
      keep(frame.files());
    } catch (const std::runtime_error &failure) {
      frame.log(VP::Level::error, failure.what());
    }
  }

  // Whole, through the file port, which writes a temp file and renames it over the old
  // one (RA04). Throws naming a save the disk refuses.
  void keep(VP::FilePort &files) {
    if (_ini.empty() || _refused)
      return;
    files.save(_ini, text_of(_arranged));
    _saved = true;
  }

  // Whether the .ini was saved since this was asked last.
  bool saved() {
    return std::exchange(_saved, false);
  }

private:
  Arranged _arranged;
  std::map<std::string, History, std::less<>> _histories; // by the .ini each changed
  std::string _ini;
  bool _refused = false; // the .ini holds a mistake, which no save writes over
  bool _saved = false;
};

} // namespace
