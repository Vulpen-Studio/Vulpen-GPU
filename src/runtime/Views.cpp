// The views this process runs. It runs past 1200 lines (CPP12): hosting and the keep
// point a save leaves change the same hosted views and the files of their folders, which
// one owner holds (A01); the steps undo takes back of them are Undo.cpp's.
#include "runtime/Views.h"

#include "baseclasses/Fail.h"
#include "runtime/Commands.h"
#include "runtime/Manifest.h"
#include "runtime/Schedule.h"
#include "runtime/Undo.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <format>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace VP {

namespace {

// "That they all may be one; as thou, Father, art in me, and I in thee, that they also
// may be one in us: that the world may believe that thou hast sent me." John 17:21

// When the file was last written. One that is gone reads as never written, so the next
// build tries it again.
std::filesystem::file_time_type stamp(const std::filesystem::path &file) {
  std::error_code gone;
  return std::filesystem::last_write_time(file, gone);
}

// A project: a view in a folder of its own, not an app beside the library nor a recipe in
// it, which build from the recipes' folder.
bool project(const View &view) {
  return !view.file.empty() && Manifest::root(view) == view.file.parent_path();
}

// A project whose files come to more than this in all keeps no save point, so one whose
// folder is a whole repository, its builds and its pictures in it, is never read into
// memory as it is hosted (A03, VK02): 256 MB.
constexpr std::uintmax_t project_most = 256 * 1024 * 1024;
// A file's time that tells nothing, so the file is read again.
constexpr auto unsure = std::filesystem::file_time_type::min();
// A file written again within this of a write may show the first one's time, as FAT keeps
// two seconds.
constexpr auto time_step = std::chrono::seconds(2);

// A file as a save point keeps it: its text, and the size and the time it had as it was
// read, by which a later walk knows it stayed and reads it no more. In such a walk one
// that stayed has no text, as the save point's is its own, nor has one only named.
struct KeptFile {
  std::optional<std::string> text;
  std::uintmax_t size = 0;
  std::filesystem::file_time_type time = unsure;
  bool stayed = false;
};

// A project's files and folders, each by its path from the project's folder, a folder's
// ending in /, but the hidden ones, as .vulpen/, where the parts keep what a run
// rewrites as it goes, and the links, which lead to what is none of its own; and apart,
// the files too large or unreadable to keep.
struct Kept {
  bool there = false; // the project's folder
  bool past = false;  // past project_most, so nothing of it is kept nor put back
  std::map<std::string, KeptFile, std::less<>> files;
  std::set<std::string, std::less<>> folders;
  std::vector<std::string> left;
};

// What the folder holds, no text read. room: the bytes its files may still come to,
// past which the walk ends.
void walk(FilePort &files,
          const std::filesystem::path &folder,
          const std::string &inside,
          std::uintmax_t &room,
          Kept &kept) {
  for (const std::string &name : files.list((folder / inside).string())) {
    if (kept.past)
      return;
    if (name.starts_with('.'))
      continue;
    std::string path = inside + name;
    // The port's test, as a junction is no symlink to std::filesystem on Windows, and
    // one back into the project would be walked without end.
    if (files.linked((folder / inside / name.substr(0, name.find('/'))).string()))
      continue;
    if (name.ends_with('/')) {
      walk(files, folder, path, room, kept);
      kept.folders.insert(std::move(path));
      continue;
    }
    std::error_code unsized;
    std::error_code untimed;
    const std::uintmax_t size = std::filesystem::file_size(folder / path, unsized);
    const auto time = std::filesystem::last_write_time(folder / path, untimed);
    if (unsized || untimed || size > kept_most) {
      kept.left.push_back(std::move(path));
    } else if (size > room) {
      kept.past = true;
    } else {
      room -= size;
      kept.files.emplace(std::move(path), KeptFile{.size = size, .time = time});
    }
  }
}

// The texts of the files a walk found, but of each that stayed as was holds it, by its
// size and its time; one was does not hold only with made, as a comparison needs its name
// alone. The time was asked before the read, so a write between them shows.
void read(FilePort &files,
          const std::filesystem::path &folder,
          const Kept &was,
          bool made,
          Kept &kept) {
  for (auto at = kept.files.begin(); at != kept.files.end();) {
    auto &[path, file] = *at;
    const auto before = was.files.find(path);
    const bool held = before != was.files.end();
    if (held && before->second.size == file.size && before->second.time == file.time) {
      file.stayed = true;
    } else if (held || made) {
      try {
        file.text = files.read((folder / path).string());
      } catch (const std::runtime_error &) {
        kept.left.push_back(path); // gone or locked since the walk
        at = kept.files.erase(at);
        continue;
      }
    }
    ++at;
  }
}

// A project's files as they are now, to compare with what was kept: one made since by its
// name alone.
Kept now_of(FilePort &files, const std::filesystem::path &folder, const Kept &was) {
  Kept now;
  std::error_code missing;
  if (!std::filesystem::is_directory(folder, missing))
    return now;
  now.there = true;
  std::uintmax_t room = std::numeric_limits<std::uintmax_t>::max();
  walk(files, folder, {}, room, now);
  read(files, folder, was, false, now);
  return now;
}

// The same but for each file made since that a param of a node names, counted from its
// node's folder, as a picture or a table the node was asked to write: no work a save
// would keep, so nothing names it as lost nor deletes it. One in a folder made since goes
// with that folder, as its node does.
Kept unasked_now(FilePort &files, const View &view, const Kept &was) {
  const std::filesystem::path folder = view.file.parent_path();
  Kept now = now_of(files, folder, was);
  const auto held = [&](const std::filesystem::path &inside) {
    return inside.empty() ? was.there
                          : was.folders.contains(inside.generic_string() + "/");
  };
  for (const Node &node : view.nodes)
    for (const Param &param : node.params)
      if (const auto named = below(folder / folder_in(view, node.name) / param.value, folder);
          named && held(named->parent_path()) &&
          !was.files.contains(named->generic_string()))
        now.files.erase(named->generic_string());
  return now;
}

// A project's files as they are now, to keep; none for a view that is no project. was:
// what was kept before, which still holds the texts of the files that stayed (carry).
// written: the time of a file written just now, by the clock the disk keeps, as view
// save's manifest; a file no older than that may be written again and show the same time,
// so its own is not kept, and with none no file's is. most: the bytes past which none
// are.
Kept kept_of(FilePort &files,
             const View &view,
             const Kept &was = {},
             std::filesystem::file_time_type written = unsure,
             std::uintmax_t most = project_most) {
  Kept kept;
  const std::filesystem::path folder = view.file.parent_path();
  std::error_code missing;
  if (!project(view) || !std::filesystem::is_directory(folder, missing))
    return kept;
  walk(files, folder, {}, most, kept);
  if (kept.past)
    return {.there = true, .past = true};
  kept.there = true;
  read(files, folder, was, true, kept);
  for (auto &[path, file] : kept.files)
    if (written == unsure || file.time > written - time_step)
      file.time = unsure;
  return kept;
}

// The texts of the files that stayed, from the save point the new one replaces.
void carry(Kept &was, Kept &kept) {
  for (auto &[path, file] : kept.files)
    if (std::exchange(file.stayed, false))
      file.text = std::move(was.files.find(path)->second.text);
}

// Whether a file a later walk found holds what was kept of it.
bool alike(const KeptFile &kept, const KeptFile &now) {
  return now.stayed || kept.text == now.text;
}

// A file left out of what was kept, too large or unreadable then: nothing can put it
// back, and it was there, so it is never one made since.
bool left_out(const Kept &kept, std::string_view path) {
  return std::ranges::find(kept.left, path) != kept.left.end();
}

// What differs from what was kept, sorted: a file changed, made or deleted since, and a
// folder made or deleted since. None for a project past what one keeps.
std::vector<std::string> differences(const Kept &kept, const Kept &now) {
  std::vector<std::string> changed;
  if (kept.past)
    return changed;
  for (const auto &[path, file] : now.files)
    if (const auto found = kept.files.find(path);
        found == kept.files.end() ? !left_out(kept, path) : !alike(found->second, file))
      changed.push_back(path);
  for (const auto &[path, file] : kept.files)
    if (!now.files.contains(path))
      changed.push_back(path);
  for (const std::string &folder : now.folders)
    if (!kept.folders.contains(folder))
      changed.push_back(folder);
  for (const std::string &folder : kept.folders)
    if (!now.folders.contains(folder))
      changed.push_back(folder);
  std::ranges::sort(changed);
  return changed;
}

// The files made since deleted, the folders made for them after them, deepest first, as
// a/b/ sorts after a/, and the files changed or deleted since written as kept; a folder
// kept that a delete emptied and took made again. A file too large to keep now, as a clip
// a node goes on recording, stays as it is, as one too large then does. The port deletes
// and writes, so an editor showing one of them follows (RA04: each write a temp renamed
// over the file). now: what of them it holds against what was kept.
void put_back(FilePort &files,
              const std::filesystem::path &folder,
              const Kept &kept,
              const Kept &now) {
  if (kept.past)
    return; // it names no file, so each would go as made since
  for (const auto &[path, file] : now.files)
    if (!kept.files.contains(path) && !left_out(kept, path))
      files.remove((folder / path).string());
  for (auto made = now.folders.rbegin(); made != now.folders.rend(); ++made) {
    std::error_code gone;
    if (!kept.folders.contains(*made) &&
        std::filesystem::is_empty(folder / *made, gone) && !gone)
      files.remove((folder / *made).string());
  }
  for (const auto &[path, file] : kept.files)
    if (const auto found = now.files.find(path);
        found == now.files.end() ? !left_out(now, path) : !alike(file, found->second))
      files.save((folder / path).string(), *file.text);
  for (const std::string &held : kept.folders) {
    std::error_code missing;
    if (!std::filesystem::exists(folder / held, missing))
      files.make((folder / held).string());
  }
  std::error_code missing;
  if (kept.there && !std::filesystem::exists(folder, missing))
    files.make(folder.string());
}

// How a project's save point moved: each file and folder one side keeps and the other
// does not alike, as it was and as it went, so a step holds what moved, never a copy of
// a project (A03). A file with no text is none on that side.
struct KeptMove {
  std::map<std::string, std::array<KeptFile, 2>, std::less<>> files;
  std::map<std::string, std::array<bool, 2>, std::less<>> folders;
  std::array<std::vector<std::string>, 2> left;
  std::array<bool, 2> past{};
};

KeptMove save_point_move(const Kept &was, const Kept &now) {
  KeptMove by{.left = {was.left, now.left}, .past = {was.past, now.past}};
  for (const auto &[path, file] : was.files)
    if (const auto found = now.files.find(path); found == now.files.end())
      by.files[path] = {file, KeptFile()};
    else if (!alike(file, found->second))
      by.files[path] = {file, found->second};
  for (const auto &[path, file] : now.files)
    if (!was.files.contains(path))
      by.files[path] = {KeptFile(), file};
  for (const std::string &folder : was.folders)
    if (!now.folders.contains(folder))
      by.folders[folder] = {true, false};
  for (const std::string &folder : now.folders)
    if (!was.folders.contains(folder))
      by.folders[folder] = {false, true};
  return by;
}

// The save point as it was, at undo, or as it went, at redo.
void move_save_point(Kept &kept, const KeptMove &by, bool again) {
  const std::size_t side = again ? 1 : 0;
  for (const auto &[path, sides] : by.files)
    if (sides[side].text)
      kept.files.insert_or_assign(path, sides[side]);
    else
      kept.files.erase(path);
  for (const auto &[folder, there] : by.folders)
    if (there[side])
      kept.folders.insert(folder);
    else
      kept.folders.erase(folder);
  kept.left = by.left[side];
  kept.past = by.past[side];
}

// A text behind its length, as 5:hello, so one of any bytes, as a file's, is read back.
void put(std::string &out, std::string_view text) {
  std::format_to(std::back_inserter(out), "{}:{}", text.size(), text);
}

std::string_view take(std::string_view &rest) {
  std::size_t size = 0;
  const char *const last = rest.data() + rest.size();
  const auto [end, failed] = std::from_chars(rest.data(), last, size);
  if (failed != std::errc() || end == last || *end != ':' ||
      size > static_cast<std::size_t>(last - end) - 1)
    fail("no save points as a restart writes them");
  const std::string_view text(end + 1, size);
  rest = std::string_view(text.data() + size, last);
  return text;
}

// A project as its save point keeps its manifest; empty where it keeps none, as of a
// view that started with no file.
View saved_view(const Kept &kept, const std::filesystem::path &file) {
  const auto found = kept.files.find(file.filename().string());
  return found == kept.files.end() ? Manifest::empty(file)
                                   : Manifest::load(file, *found->second.text);
}

// That a project keeps no save point, so nobody counts on one.
void say_past(const Log &log, Level level, const View &view) {
  log.write(level,
            Tag::run,
            std::format("{}: its folder holds more than {} MB of files, so no save point "
                        "keeps them: view close and quit ask nothing and leave them as "
                        "they are, and their force puts none back",
                        view.file.string(),
                        project_most >> 20));
}

// Throws naming what keeps it from running: a recipe the library lacks, or a cycle that
// runs through the nodes of a recipe a node uses, which no single edit could show.
std::unique_ptr<View> flat_of(const View &view, Recipes &recipes) {
  auto flat = std::make_unique<View>(Manifest::flatten(view, recipes));
  Schedule::order(*flat);
  return flat;
}

// And as a run takes it, each draw's color named, so the window opens by it: before, the
// view as it was unfolded, none where a build may have made its shaders anew.
std::unique_ptr<View> flat_of(const View &view,
                              Recipes &recipes,
                              const std::filesystem::path &views,
                              const View *before) {
  auto flat = flat_of(view, recipes);
  Schedule::name_colors(*flat, before, views);
  return flat;
}

// Each line names its manifest in its folder, as a node's errors do.
void note(const Log &log,
          const View &view,
          Level level,
          const std::vector<std::string> &notes) {
  const std::string file =
      (view.file.parent_path().filename() / view.file.filename()).generic_string();
  for (const std::string &text : notes)
    log.write(level, Tag::run, std::format("{}: {}", file, text));
}

// The view, but the connections its file held alike first, in the file's order, then
// those it changed or made, in its own. Their order means nothing to a run, as each
// port joins one connection, found by that port or by its name; so the lines from the
// file to it touch only the connections the view changed, and one changed in the file
// beside them, as by hand, stays as the file holds it.
View alike_first(const View &read, View view) {
  std::ranges::stable_sort(view.connections, {}, [&](const Connection &connection) {
    return std::ranges::find(read.connections, connection) - read.connections.begin();
  });
  return view;
}

} // namespace

// One view and its schedule. Edits and save work on the view as its manifest says, and
// the schedule runs it with the recipes its nodes use unfolded, so it outlives the
// schedule.
struct Views::Hosted {
  std::string name;   // empty for the start view
  std::string parent; // the name of the view whose manifest names it
  std::unique_ptr<View> view;
  std::unique_ptr<View> flat;
  // What commands made of the view since, both ways; null when nothing.
  std::unique_ptr<View> edited;
  std::unique_ptr<View> edited_flat;
  std::filesystem::file_time_type read; // the manifest's, when last read or saved
  // The view as its manifest held it then: an app's edits since are the lines from it to
  // the view as it runs, which a read again carries over the file.
  std::unique_ptr<View> as_read;
  // How many primitives the log kept when the manifest last held all of the view: as it
  // was hosted or saved. A project's edits since then are what a restart replays, and a
  // read again.
  std::size_t marked = 0;
  std::unique_ptr<Schedule> schedule; // null until the frame after it was hosted
  // Where its schedule's draws into its window go.
  Schedule::Into into = Schedule::Into::window;
  // Its files as at its hosting or last save, which a forced close or quit puts back;
  // none for an app, a library view or a project past what one keeps.
  Kept kept;
  // It has taken the window of a view beside it, so it keeps the window until it closes.
  bool presented = false;
  bool resting = false; // nothing showed it the frame before (pull)
  // The image of its own it shows in its window's place (view show), empty for none, and
  // its slot as the views taking its window last took it; and how many lines named one.
  std::string shows;
  // The image it showed until its node gave none, as one in error does not: shown again
  // once the node gives it, while the view holds the node and no view show said
  // otherwise.
  std::string missed;
  std::uint64_t image_asks = 0;
  std::optional<std::uint32_t> shown_slot;
  bool removed = false; // its schedule goes before the next frame

  const View &current() const {
    return edited ? *edited : *view;
  }
  // The view the next frame runs.
  const View &next() const {
    return edited ? *edited_flat : *flat;
  }
};

// The start view is built before any command registers, so no command
// is left to a handler whose constructor threw.
Views::Views(
    const Wiring &wiring, View view, Commands &commands, Recipes &recipes, Lines lines)
    : _wiring(wiring), _port(commands), _recipes(recipes), _lines(lines), _hosted([&] {
        std::vector<std::unique_ptr<Hosted>> hosted;
        Hosted &host = *hosted.emplace_back(std::make_unique<Hosted>());
        host.read = stamp(view.file);
        host.as_read = std::make_unique<View>(view);
        host.kept = kept_of(commands.files(), view);
        if (host.kept.past)
          say_past(wiring.log, Level::info, view);
        host.view = std::make_unique<View>(std::move(view));
        host.flat = flat_of(*host.view, recipes, wiring.views, nullptr);
        host.schedule =
            std::make_unique<Schedule>(wiring, "", *host.flat, Schedule::Into::window);
        return hosted;
      }()),
      _schedules{_hosted.front()->schedule.get()},
      _steps(std::make_unique<Undo>(commands.files(), *this, commands)) {
  follow({}, _hosted.front()->current());
  _save =
      commands.add("view save",
                   "writes the view over its manifest, keeping the comments in it, "
                   "and keeps a project's files as they are, which view close force "
                   "and quit force put back; a line typed writes the manifest anyway; "
                   "refused for an app's view, which every run of the app starts from",
                   *this,
                   Primitive::save);
  _save_force = commands.add("view save force",
                             "writes the view over its manifest as view save does, an "
                             "app's too, as when a person changes the app itself",
                             *this,
                             Primitive::save);
  _list = commands.add("view list",
                       "lists every view vulpen hosts, with its file, by the name a line "
                       "addresses it with, : the view vulpen started with, and marks the "
                       "current one, where lines go",
                       *this);
  _show = commands.add("view show [<port>]",
                       "shows an image of the view, by node.port, in its window's place "
                       "to the views taking its window, the view running only what "
                       "that image needs; with none, its window again",
                       *this);
  _clear = commands.add("image clear <port>",
                        "drops the pixels of an image a node's C++ fills, named by that "
                        "port or one that samples it, until the node fills it again",
                        *this);
  _undo = commands.add(
      "undo",
      "takes back the last line a person ran to the view, typed, picked from a menu or "
      "sent by the graph's keys, that changed a project, the app it named, or files: "
      "its graph edits and the files it made, removed, moved, copied or wrote; each "
      "view keeps its own lines, a line to an app is the app's, as a desk's layout "
      "line is the ide's, which `ide: undo` takes back, and a line that hosted a view or "
      "let one go, as view load and view close, is its host's; refused while a later "
      "line of another view that changed the same project, node of an app, or file is "
      "not taken back",
      *this);
  _redo = commands.add("redo",
                       "runs again what undo took back last in the view; refused while "
                       "an earlier line of another view that changed the same project, "
                       "node of an app, or file is taken back",
                       *this);
}

Views::~Views() = default;

View Views::read(const Log &log, const std::filesystem::path &file) {
  View view = Manifest::load(file);
  note(log, view, Level::info, Manifest::refresh(view));
  note(log, view, Level::warn, Manifest::unnamed(view));
  return view;
}

const View &Views::view() const {
  return _hosted.front()->current();
}

bool Views::shows() const {
  const Hosted *const owner = this->owner();
  return std::ranges::any_of(_hosted, [&](const std::unique_ptr<Hosted> &hosted) {
    return !hosted->removed && target(*hosted, owner) == nullptr &&
           draws_into_window(hosted->next());
  });
}

// One rebuild for all the changes since the last frame, so a script is checked as a
// whole, and a replay costs about what a load does. The new schedule takes from the old
// one, which still reads the old view, so the old view goes last. A view comes after the
// view hosting it, so where its draws go follows its host's view as rebuilt. The window's
// owner is chosen once, before any view is built, as shows() chose it, so a view built
// now for the first time is none of the views it chooses from.
bool Views::rebuild() {
  for (const std::unique_ptr<Hosted> &hosted : _hosted)
    hosted->presented = hosted->presented || (!hosted->removed && presents(*hosted));
  _owner = owner();
  bool changed = false;
  for (auto at = _hosted.begin(); at != _hosted.end();) {
    Hosted &hosted = **at;
    if (hosted.removed) {
      if (hosted.schedule)
        _wiring.log.write(Level::info,
                          Tag::run,
                          std::format("child {}: no longer hosted", hosted.name));
      at = _hosted.erase(at);
      changed = true;
      continue;
    }
    const std::optional<const Hosted *> to = target(hosted, _owner);
    const Schedule::Into into = !to   ? Schedule::Into::none
                                : *to ? Schedule::Into::image
                                      : Schedule::Into::window;
    // So a project that shows nothing says why.
    if ((into == Schedule::Into::none) != (hosted.into == Schedule::Into::none) &&
        draws_into_window(hosted.next()))
      _wiring.log.write(Level::info,
                        Tag::run,
                        into == Schedule::Into::none
                            ? std::format("child {}: draws nowhere, since {}",
                                          hosted.name,
                                          nowhere(hosted))
                            : std::format("child {}: draws again", hosted.name));
    if (hosted.edited) {
      const bool added = !hosted.schedule;
      hosted.schedule = std::make_unique<Schedule>(_wiring,
                                                   hosted.name,
                                                   *hosted.edited_flat,
                                                   into,
                                                   hosted.schedule.get(),
                                                   project(*hosted.edited));
      hosted.view = std::move(hosted.edited);
      hosted.flat = std::move(hosted.edited_flat);
      if (added)
        _wiring.log.write(Level::info,
                          Tag::run,
                          std::format("child {}: hosted from {}",
                                      hosted.name,
                                      hosted.view->file.string()));
      changed = true;
    } else if (into != hosted.into || (_refit && hosted.schedule)) {
      // The same view, its draws' pipelines made again for what they draw into now.
      hosted.schedule = std::make_unique<Schedule>(_wiring,
                                                   hosted.name,
                                                   *hosted.flat,
                                                   into,
                                                   hosted.schedule.get(),
                                                   project(*hosted.view));
      changed = true;
    }
    hosted.into = into;
    ++at;
  }
  _refit = false;
  if (changed) {
    _schedules.clear();
    for (const std::unique_ptr<Hosted> &hosted : _hosted)
      _schedules.push_back(hosted->schedule.get());
  }
  return changed;
}

void Views::refit() {
  _refit = true;
}

std::span<Schedule *const> Views::schedules() const {
  return _schedules;
}

void Views::gather(std::vector<Pass> &passes) const {
  std::vector<const Hosted *> gathered;
  gather(*_hosted.front(), passes, gathered);
  draw_into(nullptr, nullptr, passes);
}

// A view comes after the view hosting it, so going back from the last, each view it hosts
// comes before the views hosted before it, as each view's work comes before its own, and
// a view whose images it previews before it too.
void Views::gather(const Hosted &hosted,
                   std::vector<Pass> &passes,
                   std::vector<const Hosted *> &gathered) const {
  gathered.push_back(&hosted);
  for (const std::unique_ptr<Hosted> &other : _hosted | std::views::reverse)
    if (!other->removed && std::ranges::find(gathered, other.get()) == gathered.end() &&
        ((!other->name.empty() && other->parent == hosted.name) ||
         takes(hosted, *other) || previewed(hosted.name, other->name)))
      gather(*other, passes, gathered);
  // A view that draws nowhere still runs its work: its C++ cooks and its dispatches run.
  // One resting runs none, and its window keeps what it drew last, never cleared.
  if (!hosted.schedule || hosted.resting)
    return;
  hosted.schedule->work(passes);
  // Each view taking its window made an image of its own as it made the connection that
  // takes it, and each that runs gets the draws, so none shows a picture that stopped
  // (F-413); one resting samples nothing, and is drawn for again as it wakes.
  for (const std::unique_ptr<Hosted> &by : _hosted)
    if (by->schedule && !by->resting && takes(*by, hosted))
      if (const Offscreen *const image = by->schedule->window_of(hosted.name))
        draw_into(&hosted, image, passes);
}

void Views::draw_into(const Hosted *into,
                      const Offscreen *image,
                      std::vector<Pass> &passes) const {
  bool drawn = false;
  for (const std::unique_ptr<Hosted> &at : _hosted)
    if (!at->removed && at->schedule && target(*at, _owner) == into)
      drawn |= at->schedule->draws(passes, image);
  // A window no draw renders into, as a view's whose draws are all refused, still takes
  // its render pass, which clears it, so what samples it shows nothing rather than what
  // its memory held before, as another view's frame.
  if (image && !drawn)
    Schedule::clears(passes, image);
}

const Views::Hosted *Views::taker(const Hosted &hosted) const {
  for (const std::unique_ptr<Hosted> &other : _hosted)
    if (takes(*other, hosted))
      return other.get();
  return nullptr;
}

bool Views::takes(const Hosted &by, const Hosted &hosted) const {
  return !hosted.name.empty() && !by.removed && &by != &hosted &&
         (by.name == hosted.parent || (!by.name.empty() && by.parent == hosted.parent)) &&
         std::ranges::any_of(by.next().connections, [&](const Connection &connection) {
           return connection.from.view() && connection.from.node == hosted.name;
         });
}

bool Views::pull(const Unread &unread, bool rebuilt, bool framed) {
  // The previews of the frame before decide this one's order and rests; a change of them
  // gathers the passes again, as does a change of the nodes drawn alone, which are made
  // and dropped here, while the GPU runs no pass that reads them. The two lists swap, so
  // their room is kept.
  bool changed = framed && _previewing != _previewed;
  if (framed) {
    _previewed.swap(_previewing);
    _previewing.clear();
    _refused.swap(_refusing);
    _refusing.clear();
  }
  for (const std::unique_ptr<Hosted> &hosted : _hosted) {
    if (hosted->removed || !hosted->schedule)
      continue;
    const bool rests = this->rests(*hosted, unread);
    if (rests != hosted->resting)
      _wiring.log.write(Level::info,
                        Tag::run,
                        rests ? std::format("{} rests, as nothing shows it", hosted->name)
                              : std::format("{} wakes, shown again", hosted->name));
    hosted->resting = rests;
    if (hosted->schedule->resting() != rests) {
      hosted->schedule->rest(rests);
      changed = true;
    }
    changed = show(*hosted, rebuilt) || changed;
    if (rebuilt)
      hosted->schedule->stale_alone();
    if (framed)
      changed = hosted->schedule->ready_alone(_schedules) || changed;
  }
  return changed;
}

bool Views::pictured() const {
  return std::ranges::any_of(_hosted, [](const std::unique_ptr<Hosted> &hosted) {
    return !hosted->removed && !hosted->resting && !Manifest::app(hosted->current());
  });
}

// As rests decides, with the reads of the views before it in the order hosted, whose
// schedules cooked this frame before its own; a view after it read nothing yet. So a view
// a host hosts, resting as its host did, wakes once the host woke before it.
bool Views::wake(const Schedule &next, const Unread &unread) {
  const auto at = std::ranges::find_if(_hosted, [&](const std::unique_ptr<Hosted> &each) {
    return each->schedule.get() == &next;
  });
  if (at == _hosted.end() || (*at)->removed || !(*at)->resting)
    return false;
  const auto now =
      [&](std::string_view view, std::string_view node, std::string_view port) {
        return std::ranges::none_of(_hosted.begin(),
                                    at,
                                    [&](const std::unique_ptr<Hosted> &each) {
                                      return each->name == view;
                                    }) ||
               unread(view, node, port);
      };
  // By reference, so the function copies no closure, which a frame would allocate for
  // (CPP10).
  if (rests(**at, Unread(std::ref(now))))
    return false;
  _wiring.log.write(
      Level::info, Tag::run, std::format("{} wakes, shown again", (*at)->name));
  (*at)->resting = false;
  (*at)->schedule->rest(false);
  return true;
}

// Of the view the line addresses, which a view taking its window shows: a project, not
// the start view, whose window nothing takes. A view not built yet, as one a restart
// hosts again, is asked for the image once it is (show).
void Views::show_image(Call &call) {
  Hosted *const found = hosted(_port.addressed());
  if (!found || found->name.empty())
    throw std::runtime_error("view show shows an image of a hosted view in its window's "
                             "place: a line names the view, as `<view>: view show "
                             "<node.port>`, or goes to it while it is current");
  found->missed.clear();
  if (call.arguments().empty()) {
    found->shows.clear();
    return call.reply(std::format("{} shows its window again", found->name));
  }
  const std::string_view image = call.arguments().front();
  if (found->schedule && !found->schedule->image_slot(image)) {
    std::string names;
    for (const std::string &name : found->schedule->images())
      names.append(names.empty() ? "" : ", ").append(name);
    fail("{} has no image {}; {}",
         found->name,
         image,
         names.empty() ? "it has none" : std::format("its images are {}", names));
  }
  found->shows = image;
  ++found->image_asks;
  call.reply(std::format("{} shows {} in its window's place, running only what it needs",
                         found->name,
                         image));
}

// An image an edit took away, as its node's removal, gives the window back, named once.
// One whose node only fails to give it, as a shader saved with a mistake, is missed: it
// shows again once the node gives it, so a view show outlives the mistake (A02).
bool Views::show(Hosted &hosted, bool rebuilt) {
  std::optional<std::uint32_t> slot;
  if (hosted.shows.empty() && !hosted.missed.empty()) {
    const std::string_view node =
        std::string_view(hosted.missed).substr(0, hosted.missed.rfind('.'));
    if (!hosted.flat->node(node)) {
      hosted.missed.clear();
    } else if (hosted.schedule->image_slot(hosted.missed)) {
      _wiring.log.write(Level::info,
                        Tag::run,
                        std::format("{} shows {} in its window's place again, as it is "
                                    "there again",
                                    hosted.name,
                                    hosted.missed));
      hosted.shows = std::exchange(hosted.missed, {});
      ++hosted.image_asks;
    }
  }
  if (!hosted.shows.empty() && !(slot = hosted.schedule->image_slot(hosted.shows))) {
    const std::string_view node =
        std::string_view(hosted.shows).substr(0, hosted.shows.rfind('.'));
    const bool held = hosted.flat->node(node) != nullptr;
    _wiring.log.write(
        Level::warn,
        Tag::run,
        std::format("{} shows its window again, as it has no image {} now{}",
                    hosted.name,
                    hosted.shows,
                    held ? std::format(", and shows it again once {} gives "
                                       "it",
                                       node)
                         : std::string()));
    hosted.missed = held ? std::exchange(hosted.shows, {}) : std::string();
    hosted.shows.clear();
  }
  const bool pulled = hosted.schedule->pull(hosted.shows);
  if (pulled)
    _wiring.log.write(Level::info,
                      Tag::run,
                      hosted.shows.empty()
                          ? std::format("{} runs all its nodes again", hosted.name)
                          : std::format("{} runs {} of its {} nodes, those {} needs",
                                        hosted.name,
                                        hosted.schedule->running(),
                                        hosted.schedule->costs().size(),
                                        hosted.shows));
  // A rebuilt view taking the window samples the window, so only an image needs handing
  // to it again.
  if (slot == hosted.shown_slot && !(rebuilt && slot))
    return pulled;
  hosted.shown_slot = slot;
  const std::string window = Endpoint{hosted.name, {}}.text();
  for (const std::unique_ptr<Hosted> &other : _hosted)
    if (!other->removed && other.get() != &hosted && other->schedule &&
        std::ranges::any_of(other->next().connections, [&](const Connection &c) {
          return c.from.view() && c.from.node == hosted.name;
        }))
      other->schedule->show_instead(window, slot);
  return pulled;
}

// In the order hosted, so the view hosting it has rested already this frame.
bool Views::rests(const Hosted &hosted, const Unread &unread) const {
  if (hosted.name.empty())
    return false;
  // Before its host's rest, as a view asked of does not rest (Cook::preview).
  if (previewed(hosted.name))
    return false;
  if (const Hosted *const host = this->hosted(hosted.parent); host && host->resting)
    return true;
  // What the window shows is shown: no connection takes the window of a view whose draws
  // go into it, as the ide's, so no read of one could keep it awake (F-412).
  if (hosted.into == Schedule::Into::window)
    return false;
  // Asleep it would miss the key or the button let go, and hold it from then on.
  if (hosted.schedule->pressed())
    return false;
  const auto presenting = [&](const std::unique_ptr<Hosted> &other) {
    return other.get() != &hosted && !other->removed && other->parent == hosted.parent &&
           presents(*other);
  };
  if (std::ranges::none_of(_hosted, presenting))
    return false;
  for (const std::unique_ptr<Hosted> &other : _hosted)
    if (!other->removed && other.get() != &hosted && !other->resting)
      for (const Connection &connection : other->next().connections)
        if (connection.from.view() && connection.from.node == hosted.name &&
            std::ranges::any_of(connection.to, [&](const Endpoint &to) {
              return !unread(other->name, to.node, to.port);
            }))
          return false;
  return true;
}

bool Views::presents(const Hosted &hosted) const {
  const auto beside = [&](const Connection &connection) {
    const Hosted *const from =
        connection.from.view() ? this->hosted(connection.from.node) : nullptr;
    return from && from != &hosted && from->parent == hosted.parent;
  };
  return !hosted.name.empty() && std::ranges::any_of(hosted.next().connections, beside);
}

bool Views::draws(const Hosted &hosted) const {
  return draws_into_window(hosted.next()) ||
         std::ranges::any_of(_hosted, [&](const std::unique_ptr<Hosted> &other) {
           return !other->removed && !other->name.empty() &&
                  other->parent == hosted.name && !taker(*other) && draws(*other);
         });
}

// A view without a schedule is built this frame for the first time.
const Views::Hosted *Views::owner() const {
  const auto top = [](const Hosted &hosted) {
    return !hosted.removed && !hosted.name.empty() && hosted.parent.empty();
  };
  for (const std::unique_ptr<Hosted> &hosted : _hosted)
    if (top(*hosted) && hosted->schedule && (hosted->presented || presents(*hosted)))
      return hosted.get();
  const Hosted *holding = hosted(_port.current());
  while (holding && !holding->parent.empty())
    holding = hosted(holding->parent);
  if (holding && top(*holding) && holding->schedule && draws(*holding))
    return holding;
  for (const bool ran : {true, false})
    for (const std::unique_ptr<Hosted> &hosted : _hosted)
      if (top(*hosted) && (hosted->schedule || !ran) && draws(*hosted))
        return hosted.get();
  return nullptr;
}

std::optional<const Views::Hosted *> Views::target(const Hosted &hosted,
                                                   const Hosted *owner) const {
  if (hosted.name.empty())
    return nullptr;
  if (taker(hosted))
    return &hosted;
  const Hosted *const host = this->hosted(hosted.parent);
  if (!host)
    return nullptr;
  if (draws_into_window(host->next()) || (host->name.empty() && &hosted != owner))
    return std::nullopt;
  return target(*host, owner);
}

// Walking up as target does, to where it stopped.
std::string_view Views::nowhere(const Hosted &hosted) const {
  const Hosted &host = *this->hosted(hosted.parent);
  if (draws_into_window(host.next()))
    return "its host draws there and no connection takes its window";
  if (host.name.empty())
    return "the window shows another view";
  return nowhere(host);
}

// An app's view goes as it is, not as its edits ran: no save of its own marks where its
// file holds it, so its edits since it was hosted may name a view that a host's save
// since rewrote its file without, as the ide presenting a project closed before the
// start view was saved, which a replay refuses. The edits of the other views go first,
// as an app's lines may take the window of a view they host beside it; then the apps'
// lines, each after the lines of the app hosting it, as the views go in the order they
// were hosted; then the edits of the views an app hosts, which its lines host again. One
// no lines make comes back as its manifest holds it, with the views it hosts, which the
// log says (C09). A project set aside goes as an app's does, from its save point, which
// a restart carries where the session begins anew. Last what each view shows in its
// window's place (view show), which no manifest holds and no work set aside needs.
std::string Views::unsaved(const std::filesystem::path &folder, bool since_saved) {
  std::vector<CommandLog::Mark> first;
  std::vector<CommandLog::Mark> inside;
  std::string made;
  std::vector<std::string> carried;
  std::vector<std::string> back;
  std::string shows;
  const auto within = [&](const Hosted &hosted, const std::vector<std::string> &apps) {
    for (const Hosted *host = this->hosted(hosted.parent); host && !host->name.empty();
         host = this->hosted(host->parent))
      if (std::ranges::find(apps, host->name) != apps.end())
        return true;
    return false;
  };
  for (const std::unique_ptr<Hosted> &hosted : _hosted) {
    if (hosted->removed)
      continue;
    if (within(*hosted, back)) {
      _wiring.log.write(Level::warn,
                        Tag::run,
                        std::format("{}: {} is not hosted again, as the app's view "
                                    "hosting it comes back as its manifest holds it",
                                    since_saved ? "the lines set aside" : "quit restart",
                                    hosted->name));
      continue;
    }
    if (!since_saved && !hosted->shows.empty())
      shows += std::format("{}: view show {}\n", hosted->name, hosted->shows);
    if (app(*hosted) || (since_saved && project(hosted->current()))) {
      const std::optional<std::vector<std::string>> lines_of =
          as_it_is(*hosted, since_saved);
      (lines_of ? carried : back).push_back(hosted->name);
      for (const std::string &line : lines_of.value_or(std::vector<std::string>()))
        made += std::format("{}: {}\n", hosted->name, line);
      continue;
    }
    (within(*hosted, carried) ? inside : first).push_back({hosted->name, hosted->marked});
  }
  return _port.session().after(first, folder) + made +
         _port.session().after(inside, folder) + shows;
}

// The lines from its manifest, as it held the view when last read or saved, to the view,
// each refused as a replay would refuse it, as for one that leaves the view unable to
// unfold; none for one no lines make, which then comes back as its manifest holds it, the
// log saying why. Not from the manifest as it is now: one changed on disk since, which a
// run with the engine's headers changed reads no more, holds what the view lacks, as a
// node a pull added, and lines from it would take that out again in the new vulpen (V08).
// As a read again carries them, so what the file changed beside the view's edits stays.
// since_saved, of a project: from its manifest as its save point keeps it.
std::optional<std::vector<std::string>> Views::as_it_is(const Hosted &hosted,
                                                        bool since_saved) {
  const bool from_saved = since_saved && !app(hosted);
  // Its files stay as they are, so its manifest holds it.
  if (from_saved && hosted.kept.past)
    return std::vector<std::string>();
  std::string why;
  try {
    const View from =
        from_saved ? saved_view(hosted.kept, hosted.current().file) : *hosted.as_read;
    return _lines(from, alike_first(from, hosted.current()), beside(hosted.name), this);
  } catch (const std::runtime_error &failure) {
    why = failure.what();
  }
  _wiring.log.write(Level::warn,
                    Tag::run,
                    std::format("{}: {} comes back as {} {}: {}",
                                since_saved ? "the lines set aside" : "quit restart",
                                hosted.name,
                                hosted.current().file.string(),
                                from_saved ? "last held it, and as it was, its manifest "
                                             "is set aside beside them"
                                           : "holds it",
                                why));
  return std::nullopt;
}

bool Views::app(const Hosted &hosted) {
  return !hosted.name.empty() && !project(hosted.current());
}

std::vector<std::string> Views::beside(std::string_view name) {
  std::vector<std::string> names;
  const Hosted *const found = hosted(name);
  if (!found || !app(*found))
    return names;
  if (const Hosted *const host = hosted(found->parent))
    for (const Child &child : host->current().children)
      if (child.name != name)
        names.push_back(child.name);
  return names;
}

// By what each project's save point keeps that its files do not hold alike, a record
// each behind the project's own: a file as it was, or none by that name; a folder there
// or not; and every file too large to keep. What a step of undo holds of a save (A03),
// so it is as large as the work no view save kept, never as the project.
std::string Views::save_points() {
  std::string text;
  const auto record = [&](std::string_view kind, std::string_view of) {
    put(text, kind);
    put(text, of);
  };
  for (const std::unique_ptr<Hosted> &hosted : _hosted) {
    if (hosted->removed || !project(hosted->current()) || hosted->kept.past)
      continue;
    record("view", hosted->name);
    const KeptMove by = save_point_move(
        hosted->kept,
        now_of(_port.files(), hosted->current().file.parent_path(), hosted->kept));
    for (const std::string &path : by.left[0])
      record("left", path);
    for (const auto &[path, sides] : by.files) {
      record(sides[0].text ? "file" : "no file", path);
      if (sides[0].text)
        put(text, *sides[0].text);
    }
    for (const auto &[folder, there] : by.folders)
      record(there[0] ? "folder" : "no folder", folder);
  }
  return text;
}

void Views::take_save_points(std::string_view text) {
  std::vector<std::pair<std::string, KeptMove>> moves;
  while (!text.empty()) {
    const std::string_view kind = take(text);
    const std::string of(take(text));
    if (kind == "view")
      moves.emplace_back(of, KeptMove());
    else if (moves.empty())
      fail("no save points as a restart writes them: {} {} is of no view", kind, of);
    else if (KeptMove &by = moves.back().second; kind == "left")
      by.left[0].push_back(of);
    else if (kind == "file")
      by.files[of][0].text = take(text);
    else if (kind == "no file")
      by.files[of] = {};
    else if (kind == "folder" || kind == "no folder")
      by.folders[of] = {kind == "folder", false};
    else
      fail("no save points as a restart writes them: {} {}", kind, of);
  }
  // One that grew past what a project keeps since keeps none here, as its hosting said.
  for (const auto &[name, by] : moves)
    if (Hosted *const found = hosted(name);
        found && project(found->current()) && !found->kept.past)
      move_save_point(found->kept, by, false);
}

// Each once, as the apps share the recipes' folder.
std::vector<std::pair<std::string, std::filesystem::path>> Views::roots() const {
  std::vector<std::pair<std::string, std::filesystem::path>> roots;
  for (const std::unique_ptr<Hosted> &hosted : _hosted)
    if (const std::filesystem::path root = Manifest::root(hosted->current());
        !hosted->removed && std::ranges::none_of(roots, [&](const auto &named) {
          return named.second == root;
        }))
      roots.emplace_back(hosted->current().name, root);
  return roots;
}

// By index: a manifest read again may host more views, which come after.
void Views::reload(std::span<const std::string> views) {
  for (std::size_t index = 0; index < _hosted.size(); ++index)
    if (!_hosted[index]->removed &&
        std::ranges::find(views, _hosted[index]->current().name) != views.end())
      reload(*_hosted[index]);
}

// A change waiting for the next frame, as an edit does, so whoever builds the frame
// sees the view first: the window must be open before a draw's pipeline is made.
void Views::reload(Hosted &hosted) {
  if (const auto time = stamp(hosted.current().file); time != hosted.read) {
    try {
      reread(hosted);
      hosted.read = time;
      _wiring.log.write(Level::info,
                        Tag::run,
                        std::format("read {} again, as it changed on disk",
                                    hosted.current().file.string()));
      return;
    } catch (const std::exception &failure) {
      _wiring.log.write(Level::error,
                        Tag::mod,
                        std::format("{}; the running graph stays", failure.what()));
    }
  }
  if (hosted.edited)
    return;
  // The same view, so the rebuild takes the new modules and SPIR-V and keeps the rest; a
  // node's folder, or a used recipe's view.vlp, may have changed with them.
  View view = *hosted.view;
  const std::vector<std::string> notes = Manifest::refresh(view);
  try {
    hosted.edited_flat = flat_of(view, _recipes, _wiring.views, nullptr);
    hosted.edited = std::make_unique<View>(std::move(view));
    note(_wiring.log, *hosted.edited, Level::info, notes);
  } catch (const std::exception &failure) {
    _wiring.log.write(Level::error,
                      Tag::mod,
                      std::format("{}; the running graph stays", failure.what()));
    hosted.edited_flat = std::make_unique<View>(*hosted.flat);
    hosted.edited = std::make_unique<View>(*hosted.view);
  }
}

// Over an edit waiting for the next frame too, as the files may have changed after it in
// the same line: remove deletes a node's files after its node remove keep.
void Views::relist() {
  for (const std::unique_ptr<Hosted> &hosted : _hosted) {
    if (hosted->removed)
      continue;
    View view = hosted->current();
    const std::vector<std::string> notes = Manifest::refresh(view);
    if (std::ranges::equal(view.nodes,
                           hosted->current().nodes,
                           std::ranges::equal_to{},
                           &Node::files,
                           &Node::files))
      continue;
    try {
      hosted->edited_flat = flat_of(view, _recipes, _wiring.views, &hosted->next());
      hosted->edited = std::make_unique<View>(std::move(view));
      note(_wiring.log, *hosted->edited, Level::info, notes);
    } catch (const std::exception &failure) {
      _wiring.log.write(Level::error, Tag::mod, failure.what());
    }
  }
}

// The manifest as it is now, and over it what the view gained since its file last held
// it, so a view a command hosted, as the ide the arguments name, runs on, and no edit is
// lost: a project's edits since, replayed as a restart replays them (V08), their mark
// staying, as the file holds them no more than before; an app's as the lines from the
// view its file held to the view as it runs, as a restart carries it, since its edits
// may name a view no longer hosted. Those lines change only what the view changed, so
// what the file changed beside it stays; the connections the view changed run after the
// rest then. One no lines make runs as the file holds it, as the log says (C09).
void Views::reread(Hosted &hosted) {
  if (!app(hosted)) {
    const CommandLog::Mark mark{hosted.name, hosted.marked};
    return read_again(hosted, _port.session().after(std::span(&mark, 1), {}), true);
  }
  std::string carried;
  try {
    for (const std::string &line : _lines(*hosted.as_read,
                                          alike_first(*hosted.as_read, hosted.current()),
                                          beside(hosted.name),
                                          this))
      carried += std::format("{}: {}\n", hosted.name, line);
  } catch (const std::runtime_error &failure) {
    _wiring.log.write(Level::warn,
                      Tag::mod,
                      std::format("{} read again: {}, so the view runs as it holds it",
                                  hosted.current().file.string(),
                                  failure.what()));
  }
  read_again(hosted, carried, true);
}

void Views::as_file(std::string_view name) {
  Hosted *const found = hosted(name);
  if (!found || !app(*found))
    return;
  read_again(*found, {}, false);
  _wiring.log.write(Level::warn,
                    Tag::run,
                    std::format("restart: {} comes back as {} holds it, as a line of it "
                                "was refused",
                                found->name,
                                found->current().file.string()));
}

// The manifest as it is now, and over it the lines given. Hosting follows once they all
// ran, so no view goes and comes back anew between two of them. Throws, the view left as
// it runs, for a manifest that does not load, or that names a view which cannot be
// hosted; and, where the view keeps what runs, for one that would close a view a command
// hosted in it, as the ide the arguments name, by refusing the line that hosts it, as
// once a node takes its name, or, of an app, the window, so an edit never takes away
// what a person works in. Whoever means it closes the view, or starts anew.
void Views::read_again(Hosted &hosted, std::string_view unsaved, bool keeps) {
  auto view = std::make_unique<View>(read(_wiring.log, hosted.current().file));
  auto flat = flat_of(*view, _recipes, _wiring.views, nullptr);
  auto as_read = std::make_unique<View>(*view);
  const View before = hosted.current();
  const bool shown = keeps && app(hosted) && shows();
  std::unique_ptr<View> was = std::exchange(hosted.edited, std::move(view));
  std::unique_ptr<View> was_flat = std::exchange(hosted.edited_flat, std::move(flat));
  try {
    const std::vector<std::string> refused = _port.replay(unsaved);
    const auto holds = [](const View &of, const Child &child) {
      return std::ranges::find(of.children, child.name, &Child::name) !=
             of.children.end();
    };
    if (keeps && !refused.empty())
      for (const Child &child : before.children)
        if (!holds(hosted.current(), child) && !holds(*hosted.as_read, child))
          fail("{} read again would close {}, as its line is refused: {}",
               hosted.current().file.string(),
               child.name,
               joined(refused, "; "));
    if (shown && !shows())
      fail("{} read again would close the window, as no node would draw into it",
           hosted.current().file.string());
    for (const std::string &line : refused)
      _wiring.log.write(Level::warn,
                        Tag::mod,
                        std::format("{} read again: {}, so it is not replayed",
                                    hosted.current().file.string(),
                                    line));
    follow(hosted.name, hosted.current());
  } catch (...) {
    hosted.edited = std::move(was);
    hosted.edited_flat = std::move(was_flat);
    throw;
  }
  hosted.as_read = std::move(as_read);
  // What was written there is no step's, so undo of an earlier line leaves it (RA04).
  _steps->note(hosted.name, project(before), before, hosted.current());
}

const View *Views::find(std::string_view name) {
  const Hosted *const found = hosted(name);
  return found ? &found->current() : nullptr;
}

const View *Views::unfolded(std::string_view name) {
  const Hosted *const found = hosted(name);
  return found ? &found->next() : nullptr;
}

std::uint64_t Views::image_asks(std::string_view name) {
  const Hosted *const found = hosted(name);
  return found ? found->image_asks : 0;
}

std::span<const Cost> Views::costs(std::string_view name) {
  const Hosted *const found = hosted(name);
  return found && found->schedule ? found->schedule->costs() : std::span<const Cost>();
}

std::span<const NodePort> Views::ports(std::string_view name) {
  const Hosted *const found = hosted(name);
  return found && found->schedule ? found->schedule->ports()
                                  : std::span<const NodePort>();
}

// Another view's image only: a view's own images its nodes sample by connections, which
// place the barriers (V10). Handed from the frame after the first ask, once the passes
// were gathered with the sampled view's first; never by a view that needs the view
// asking first (needs), which the log says once.
std::optional<std::uint32_t>
Views::preview(std::string_view from, std::string_view name, std::string_view image) {
  const Hosted *const found = hosted(name);
  if (from == name || !found || found->removed || !found->schedule)
    return std::nullopt;
  if (const Hosted *const asker = hosted(from); asker && needs(*found, *asker)) {
    refusing(from, name);
    return std::nullopt;
  }
  asking(from, name);
  if (!previewed(from, name))
    return std::nullopt;
  return found->schedule->image_slot(image);
}

// As for an image: the view asked of comes first in the passes and does not rest, and
// its schedule makes the draw before the next frame's passes, which hand it on. A node of
// the view asking is refused, as its own draws would sample the image before its pass,
// and one of a view that needs the view asking first; one of a view not hosted, or not
// built yet, answers none.
Alone Views::preview_alone(std::string_view from,
                           std::string_view by,
                           std::string_view name,
                           std::string_view node,
                           glm::uvec2 size,
                           std::string_view lender) {
  if (from == name)
    return {.refused = "it is a node of the view asking, which draws only another view's "
                       "alone, whose passes come first"};
  const Hosted *const found = hosted(name);
  if (!found || found->removed || !found->schedule)
    return {};
  if (const Hosted *const asker = hosted(from); asker && needs(*found, *asker))
    return {.refused = "its view needs the view asking first, as it hosts it, takes its "
                       "window or previews it, or a view that does"};
  asking(from, name);
  const Alone alone = found->schedule->alone(from, by, node, {size.x, size.y}, lender);
  return previewed(from, name) ? alone : Alone{.refused = alone.refused};
}

// Each pair once a frame, found by its names before it is made, so asking again every
// frame makes no strings.
void Views::asking(std::string_view from, std::string_view name) {
  if (std::ranges::none_of(_previewing, [&](const auto &pair) {
        return pair.first == from && pair.second == name;
      }))
    _previewing.emplace_back(from, name);
}

// Breadth first from then, each view once, in a list whose room is kept, so asking every
// frame allocates nothing (CPP10).
bool Views::needs(const Hosted &then, const Hosted &first) {
  const auto asked =
      [](const Previews &pairs, std::string_view from, std::string_view to) {
        return std::ranges::any_of(pairs, [&](const auto &pair) {
          return pair.first == from && pair.second == to;
        });
      };
  _walked.assign(1, &then);
  for (std::size_t at = 0; at < _walked.size(); ++at) {
    const Hosted &view = *_walked[at];
    for (const std::unique_ptr<Hosted> &other : _hosted) {
      if (other->removed || std::ranges::find(_walked, other.get()) != _walked.end())
        continue;
      if ((!other->name.empty() && other->parent == view.name) ||
          asked(_previewed, view.name, other->name) ||
          asked(_previewing, view.name, other->name) || takes(view, *other)) {
        if (other.get() == &first)
          return true;
        _walked.push_back(other.get());
      }
    }
  }
  return false;
}

void Views::refusing(std::string_view from, std::string_view name) {
  const auto pair = [&](const auto &each) {
    return each.first == from && each.second == name;
  };
  if (std::ranges::any_of(_refusing, pair))
    return;
  _refusing.emplace_back(from, name);
  if (std::ranges::none_of(_refused, pair))
    _wiring.log.write(Level::warn,
                      Tag::run,
                      std::format("{} shows no image of {}, which needs it first, as it "
                                  "hosts it, takes its window or previews it, or a view "
                                  "that does",
                                  view_said(from),
                                  view_said(name)));
}

bool Views::previewed(std::string_view from, std::string_view name) const {
  return std::ranges::any_of(_previewed, [&](const auto &pair) {
    return pair.first == from && pair.second == name;
  });
}

bool Views::previewed(std::string_view name) const {
  return std::ranges::any_of(_previewed,
                             [&](const auto &pair) { return pair.second == name; });
}

std::string Views::check(std::string_view name, const View &view) {
  const Hosted *const found = hosted(name);
  return found && found->schedule ? found->schedule->check(view) : std::string();
}

// An edit that leaves the view unable to unfold, or naming a view that cannot be hosted,
// is refused, and changes nothing.
void Views::replace(std::string_view name, View view) {
  Hosted *const found = hosted(name);
  if (!found)
    fail("no view is named {}", name);
  const std::vector<std::string> notes = Manifest::refresh(view);
  auto flat = flat_of(view, _recipes, _wiring.views, &found->next());
  _steps->note(found->name, project(found->current()), found->current(), view);
  if (!_port.replaying())
    follow(found->name, view);
  found->edited_flat = std::move(flat);
  found->edited = std::make_unique<View>(std::move(view));
  note(_wiring.log, *found->edited, Level::info, notes);
}

void Views::unfolds(const View &view) {
  View copy = view;
  Manifest::refresh(copy);
  flat_of(copy, _recipes);
}

std::optional<std::string> Views::host_of(std::string_view name) {
  const Hosted *const found = hosted(name);
  if (!found || found->name.empty())
    return std::nullopt;
  return found->parent;
}

void Views::command(Call &call) {
  if (call.is(_undo) || call.is(_redo)) {
    _steps->take_back(call, _port.addressed(), call.is(_redo), _port.where());
  } else if (call.is(_save) || call.is(_save_force)) {
    Hosted *const found = hosted(_port.addressed());
    if (!found)
      throw std::runtime_error("no view to save");
    // An app's view holds the session it runs, as the ide the panes of the projects open,
    // which every later run of the app would start with.
    if (call.is(_save) && !project(found->current()))
      fail("{} is an app's view, which every run of the app starts from, so view save "
           "leaves it; view save force writes it",
           named_from(found->current().file, std::filesystem::current_path())
               .generic_string());
    save(*found);
    call.reply(
        std::format("saved {}{}",
                    named_from(found->current().file, std::filesystem::current_path())
                        .generic_string(),
                    project(found->current()) ? ", the project kept as it is now" : ""));
  } else if (call.is(_show)) {
    show_image(call);
  } else if (call.is(_list)) {
    for (const Hosted *const hosted : by_host())
      call.reply(
          std::format("{} {}{}",
                      hosted->name.empty() ? std::string(":") : hosted->name,
                      named_from(hosted->current().file, std::filesystem::current_path())
                          .generic_string(),
                      hosted->name == _port.current() ? ", current" : ""));
  } else if (call.is(_clear)) {
    Hosted *const found = hosted(_port.addressed());
    const std::string_view port = call.arguments().front();
    const std::size_t dot = port.rfind('.');
    if (!found || !found->schedule)
      throw std::runtime_error("no view runs to clear an image in");
    if (dot == std::string_view::npos)
      fail("{} is no port: node.port", port);
    found->schedule->clear_image(port_node(port), port.substr(dot + 1));
  }
}

// The host has the empty name, which no argument can give.
Views::Hosted *Views::hosted(std::string_view name) const {
  const auto found =
      std::ranges::find_if(_hosted, [&](const std::unique_ptr<Hosted> &hosted) {
        return !hosted->removed && hosted->name == name;
      });
  return found == _hosted.end() ? nullptr : found->get();
}

// So the same views list alike however they came to be hosted (C01): a restart hosts a
// view's children with it, where a line may have hosted one last. One no manifest names
// any more comes last, as hosted, so none goes unlisted.
std::vector<const Views::Hosted *> Views::by_host() const {
  std::vector<const Hosted *> listed;
  std::vector<const Hosted *> next{_hosted.front().get()}; // the next listed last
  while (!next.empty()) {
    const Hosted *const host = next.back();
    next.pop_back();
    listed.push_back(host);
    for (const Child &child : host->current().children | std::views::reverse)
      if (const Hosted *const found = hosted(child.name);
          found && found->parent == host->name &&
          std::ranges::find(listed, found) == listed.end())
        next.push_back(found);
  }
  for (const std::unique_ptr<Hosted> &hosted : _hosted)
    if (!hosted->removed && std::ranges::find(listed, hosted.get()) == listed.end())
      listed.push_back(hosted.get());
  return listed;
}

// A command addresses a hosted view by its name, so no two share one. The build tree
// mirrors each view by its folder's name, so two views running may share that only when
// they build from one folder, as the apps do from the recipes'.
void Views::host(const Child &child, const std::string &parent) {
  if (hosted(child.name))
    fail("a hosted view is named {} already", child.name);
  std::error_code missing;
  const bool exists = std::filesystem::exists(child.file, missing);
  auto view = std::make_unique<View>(exists ? read(_wiring.log, child.file)
                                            : Manifest::empty(child.file));
  for (const std::unique_ptr<Hosted> &hosted : _hosted)
    if (!hosted->removed && hosted->current().name == view->name &&
        Manifest::root(hosted->current()) != Manifest::root(*view))
      fail("child {}: {} builds as the view {}, as {} does from another folder; the "
           "build tree holds one view of each name",
           child.name,
           child.file.string(),
           view->name,
           hosted->current().file.string());
  auto flat = flat_of(*view, _recipes, _wiring.views, nullptr);
  if (!exists)
    _wiring.log.write(
        Level::info,
        Tag::run,
        std::format(
            "child {}: no view at {} yet, so it starts empty; view save writes it",
            child.name,
            child.file.string()));
  Kept kept = kept_of(_port.files(), *view);
  if (kept.past)
    say_past(_wiring.log, Level::warn, *view);
  auto as_read = std::make_unique<View>(*view);
  Hosted &hosted = *_hosted.emplace_back(
      std::make_unique<Hosted>(Hosted{.name = child.name,
                                      .parent = parent,
                                      .edited = std::move(view),
                                      .edited_flat = std::move(flat),
                                      .read = stamp(child.file),
                                      .as_read = std::move(as_read),
                                      .marked = _port.session().size(),
                                      .kept = std::move(kept)}));
  follow(hosted.name, hosted.current());
}

// The views a manifest names, hosted, and the views it no longer names taken out, with
// the views they host. A view that cannot be hosted leaves hosting as it was, and
// throws naming why.
void Views::follow(const std::string &host, const View &view) {
  const std::size_t before = _hosted.size();
  try {
    for (const Child &child : view.children) {
      const Hosted *const found = hosted(child.name);
      if (!found) {
        Views::host(child, host);
        continue;
      }
      if (found->parent != host)
        fail("a hosted view is named {} already", child.name);
      if (found->current().file != child.file)
        fail("child {} is hosted from {}; view close {} first",
             child.name,
             found->current().file.string(),
             child.name);
    }
  } catch (const std::exception &) {
    // None of them has a schedule yet, so they go at once.
    _hosted.erase(_hosted.begin() + static_cast<std::ptrdiff_t>(before), _hosted.end());
    throw;
  }
  const std::string current(_port.current()); // where lines went before any goes
  std::vector<std::string> gone;
  for (const std::unique_ptr<Hosted> &hosted : _hosted)
    if (!hosted->removed && hosted->parent == host && !hosted->name.empty() &&
        std::ranges::find(view.children, hosted->name, &Child::name) ==
            view.children.end()) {
      unhost(*hosted);
      gone.push_back(hosted->name);
    }
  // A view beside one that goes lets go of its window, as its host does on view close,
  // so nothing samples an image no view draws into. By index, as a replace may host.
  for (const std::string &name : gone)
    for (std::size_t index = 0; index < _hosted.size(); ++index) {
      const Hosted &beside = *_hosted[index];
      const auto from_it = [&](const Connection &connection) {
        return connection.from.view() && connection.from.node == name;
      };
      if (beside.removed || beside.parent != host || beside.name.empty() ||
          std::ranges::none_of(beside.current().connections, from_it))
        continue;
      View kept = beside.current();
      std::erase_if(kept.connections, from_it);
      replace(beside.name, std::move(kept));
    }
  // Lines that went to a view now gone go on to a project hosted beside it, the next
  // hosted after it, else the one before, as a closed tab gives way to its neighbour; to
  // an app, as the cli or the ide, only once no project is left, as Commands::current
  // then falls back to the views that held it.
  if (gone.empty() || hosted(current))
    return;
  const auto open_project = [](const std::unique_ptr<Hosted> &hosted) {
    return !hosted->removed && project(hosted->current());
  };
  const auto closed = std::ranges::find_if(_hosted, [&](const auto &hosted) {
    return hosted->removed && hosted->name == current;
  });
  auto next = std::find_if(closed, _hosted.end(), open_project);
  if (next == _hosted.end()) {
    const auto earlier =
        std::find_if(std::make_reverse_iterator(closed), _hosted.rend(), open_project);
    if (earlier == _hosted.rend())
      return;
    next = std::prev(earlier.base());
  }
  _port.send(std::format("view switch {}", (*next)->name));
}

void Views::unhost(Hosted &hosted) {
  hosted.removed = true;
  if (hosted.schedule)
    hosted.schedule->retire();
  for (const std::unique_ptr<Hosted> &other : _hosted)
    if (!other->removed && other->parent == hosted.name)
      unhost(*other);
}

void Views::save(Hosted &hosted) {
  write(hosted);
  Kept now = kept_of(_port.files(), hosted.current(), hosted.kept, hosted.read);
  if (now.past && !hosted.kept.past)
    say_past(_wiring.log, Level::warn, hosted.current());
  moves_with_step(hosted.name,
                  [by = save_point_move(hosted.kept, now)](Hosted &held, bool again) {
                    move_save_point(held.kept, by, again);
                  });
  carry(hosted.kept, now);
  hosted.kept = std::move(now);
  _wiring.log.write(Level::info,
                    Tag::run,
                    std::format("view save: {}", hosted.current().file.string()));
}

// The file holds the view, so a restart replays none of its edits so far, and a read
// again finds it unchanged. A manifest changed since vulpen read or saved it holds what
// the view does not, which a write would silently lose.
void Views::write(Hosted &hosted) {
  const View &view = hosted.current();
  if (unread(hosted.name))
    fail("{} changed since vulpen read it, and a save would lose that change; "
         "move the file aside to save over it",
         view.file.string());
  // Through the port, so the step of the line writing it keeps what it held (undo).
  _port.files().save(view, view.file.string());
  hosted.read = stamp(view.file);
  hosted.as_read = std::make_unique<View>(view);
  hosted.marked = _port.session().size();
}

// A project's own, never an app's or the library's, whose views the GUIs edit every
// frame (their parts' params), and whose files the library keeps.
void Views::write(std::string_view name) {
  Hosted *const found = hosted(name);
  if (!found || !project(found->current()))
    return;
  try {
    write(*found);
  } catch (const std::runtime_error &failure) {
    _wiring.log.write(Level::error, Tag::run, failure.what());
  }
}

bool Views::unread(std::string_view name) {
  const Hosted *const found = hosted(name);
  if (!found)
    return false;
  const std::filesystem::path &file = found->current().file;
  std::error_code missing;
  return std::filesystem::exists(file, missing) && stamp(file) != found->read;
}

std::vector<std::string> Views::names() {
  std::vector<std::string> names;
  for (const std::unique_ptr<Hosted> &hosted : _hosted)
    if (!hosted->removed)
      names.push_back(hosted->name);
  return names;
}

std::vector<std::string> Views::projects() {
  std::vector<std::string> names;
  for (const std::unique_ptr<Hosted> &hosted : _hosted)
    if (!hosted->removed && !hosted->name.empty() && project(hosted->current()))
      names.push_back(hosted->name);
  return names;
}

bool Views::played() {
  return std::ranges::all_of(_hosted, [](const std::unique_ptr<Hosted> &hosted) {
    return hosted->removed || project(hosted->current());
  });
}

std::vector<std::string> Views::unkept(std::string_view name) {
  const Hosted *const found = hosted(name);
  if (!found || !project(found->current()) || found->kept.past)
    return {};
  return differences(found->kept,
                     unasked_now(_port.files(), found->current(), found->kept));
}

// The step of a forced close keeps what it put back, so the project its undo hosts again
// keeps its save point, not the files undo brings back. Redo closes it again, so a file
// made since needs no text there.
void Views::put_back(std::string_view name) {
  const Hosted *const found = hosted(name);
  if (!found || !project(found->current()) || found->kept.past)
    return;
  const Kept now = unasked_now(_port.files(), found->current(), found->kept);
  moves_with_step(found->name,
                  [by = save_point_move(found->kept, now)](Hosted &held, bool again) {
                    move_save_point(held.kept, by, again);
                  });
  VP::put_back(
      _port.files(), found->current().file.parent_path(), found->kept, now);
}

// Undo takes the change back with the step, and redo makes it again, in the project of
// that name as it is hosted then: none once it is closed.
void Views::moves_with_step(const std::string &name,
                            std::function<void(Hosted &, bool)> change) {
  _steps->joins([this, name, change = std::move(change)](bool again) {
    if (Hosted *const found = hosted(name); found && project(found->current()))
      change(*found, again);
  });
}

void Views::begin_step(std::string_view line, std::string_view view) {
  _steps->begin(line, view);
}

// Once a run: who types on in the app vulpen started with knows it by then.
std::string Views::end_step(std::optional<Groups> groups) {
  const View &start = _hosted.front()->current();
  if (!_steps->end(groups) || _told_start || !Manifest::app(start))
    return {};
  _told_start = true;
  return std::format("that changed {}, the view vulpen started with and no project of "
                     "yours: `{}` takes it back, and `view new <name>` makes a project\n",
                     start.file.parent_path().filename().string(),
                     _port.current().empty() ? "undo" : ": undo");
}

void Views::drop_step() {
  _steps->drop();
}

void Views::join_step(std::size_t group) {
  _steps->join(group);
}

FilePort &Views::files() {
  return _steps->files();
}

std::size_t Views::done(std::string_view view) const {
  return _steps->done(view);
}

} // namespace VP
