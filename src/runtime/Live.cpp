#include "runtime/Live.h"

#include "baseclasses/Log.h"
#include "baseclasses/Platform.h"
#include "runtime/Commands.h"
#include "runtime/Text.h"
#include "runtime/View.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <format>
#include <functional>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

namespace VP {

namespace {

// "Jesus answered and said unto them, Destroy this temple, and in three days I will raise
// it up." John 2:19

constexpr auto scan_interval = std::chrono::milliseconds(100);
// The most of a frame a scan takes: a folder of more files than that walks, some 2,000,
// is walked over the frames after it, so no frame waits on the whole of it (VK02).
constexpr auto scan_slice = std::chrono::milliseconds(2);
constexpr const char *build_log = "live-build.log";
constexpr const char *restart_log = "restart-build.log";
// In the build folder, which every build of the tree takes first, run.sh's and run.ps1's
// too.
constexpr const char *build_lock = "build.lock";
// A view's target, by the name the build tree mirrors it by, as nodes.cmake names it, and
// the engine's, which builds the library's too.
constexpr std::string_view view_target = "vulpen_view_";
constexpr std::string_view engine_target = "vulpen";

// When the file was last written; the earliest time there is while it is not there.
std::filesystem::file_time_type written(const std::filesystem::path &file) {
  std::error_code gone;
  const auto time = std::filesystem::last_write_time(file, gone);
  return gone ? std::filesystem::file_time_type::min() : time;
}

// A file's lines that hold anything, as paths, without the \r a Windows build ends each
// with: one kept would name no view the build has, and the live build would build none.
std::vector<std::filesystem::path> lines_of(const std::filesystem::path &file) {
  const std::string text = Files::text(file);
  std::vector<std::filesystem::path> lines;
  for (const std::string_view line : lines_in(text))
    lines.emplace_back(line);
  return lines;
}

// Whether the build made all of the view last from another folder of its name, as the
// view's target wrote it once every module and shader built: as from a second checkout
// of one repository, loaded while the tree held the first.
bool built_elsewhere(const std::filesystem::path &build, const Live::Root &view) {
  const std::vector<std::filesystem::path> from =
      lines_of(build / VP_MIRROR_FOLDER / view.first / VP_BUILT_FROM_FILE);
  std::error_code unread;
  return !from.empty() && !std::filesystem::equivalent(from.front(), view.second, unread);
}

// glslang's mark before each error, and what it puts where an error names no token.
constexpr std::string_view glslang_error = "ERROR: ";
constexpr std::string_view no_token = "'' : ";
// The quotes gcc puts around a name where the locale allows, which the terminal's font
// has no glyph for, and what they read as there.
constexpr std::array<std::string_view, 2> curly_quotes{"\xe2\x80\x98", "\xe2\x80\x99"};
constexpr std::string_view plain_quote = "'";
// The rows of source a compiler quotes under an error that read with it: the row, the
// caret under its column, and a fix-it.
constexpr std::size_t quoted_rows_most = 3;
constexpr std::string_view gutter_bytes = " 0123456789+";

// Whether a line is a row of source a compiler quotes under an error, as gcc and clang
// set it: in a gutter its row's number, none for the caret's, or + for a fix-it, and a
// bar after a blank.
bool quoted_row(std::string_view line) {
  const std::size_t bar = line.find_first_not_of(gutter_bytes);
  return bar != std::string_view::npos && bar > 0 && line[bar] == '|' &&
         line[bar - 1] == ' ';
}

// The folder a line names its file in: the first a line names, as an error's words may
// name another file after it, and of those named there the deepest, as a view may host
// one inside it; npos for none.
std::size_t folder_in(std::string_view line,
                      const std::vector<std::string> &folders,
                      std::string_view &folder) {
  std::size_t found = std::string_view::npos;
  for (const std::string &each : folders)
    if (const std::size_t at = line.find(each);
        at != std::string_view::npos &&
        (at < found || (at == found && each.size() > folder.size()))) {
      found = at;
      folder = each;
    }
  return found;
}

// What a failed build said, as a person reads it: each file's first error, its file named
// from where vulpen started, as a terminal reads a path, so a press on it opens the file,
// or whole where that is outside it; its quotes plain, and under it the rows of source
// its compiler quotes, so the row it is on reads without opening the file. make's lines,
// and the errors that follow from a file's first, tell a person nothing more, so they
// show only at --log debug (C09). All of it when no line is an error in a view's file, as
// when the build could not start.
std::string first_errors(std::string_view said,
                         const std::vector<std::string> &folders,
                         const std::filesystem::path &start) {
  std::vector<std::string> files;
  std::string errors;
  std::size_t quoting = 0; // rows of source still kept under the error kept last
  for (std::string_view line : lines_in(said)) {
    if (quoting > 0 && quoted_row(line)) {
      --quoting;
      errors.append("\n").append(line);
      continue;
    }
    quoting = 0;
    if (line.starts_with(glslang_error))
      line.remove_prefix(glslang_error.size());
    else if (line.find("error") == std::string_view::npos)
      continue;
    std::string_view folder;
    const std::size_t at = folder_in(line, folders, folder);
    if (at == std::string_view::npos)
      continue;
    const std::string_view named = line.substr(at + folder.size());
    const std::string file(named.substr(0, named.find_first_of(":(")));
    if (std::ranges::find(files, file) != files.end())
      continue;
    files.push_back(file);
    const std::filesystem::path whole = std::string(folder) + file;
    const std::filesystem::path near = named_from(whole, start);
    const std::string shown = near == whole ? whole.string() : near.generic_string();
    std::string text =
        std::string(line.substr(0, at)).append(shown).append(named.substr(file.size()));
    if (const std::size_t token = text.find(no_token); token != std::string::npos)
      text.erase(token, text.find_first_not_of(' ', token + no_token.size()) - token);
    for (const std::string_view quote : curly_quotes)
      for (std::size_t mark = text.find(quote); mark != std::string::npos;
           mark = text.find(quote, mark))
        text.replace(mark, quote.size(), plain_quote);
    errors.append(errors.empty() ? "" : "\n").append(text);
    quoting = quoted_rows_most;
  }
  if (!errors.empty())
    return errors;
  std::string all(said);
  std::erase(all, '\r'); // as a Windows build ends each line, which the log shows escaped
  return all;
}

// A build of the tree off the frame thread, which takes the tree's build.lock first, and
// builds its targets one at a time, so one that fails holds back no other; what each
// said goes to one file, in turn.
class Builder {
public:
  // log: the file in the build folder what it says goes to.
  Builder(const std::filesystem::path &build, std::string_view log)
      : _build(build), _log_file(build / log), _lock_file(build / build_lock),
        _views_file(build / VP_VIEWS_FILE), _mounted_file(build / VP_MOUNTED_FILE) {}

  // roots: the views it builds, each by name and folder, which it builds the view from.
  void start(std::vector<std::string> targets, std::vector<Live::Root> roots = {}) {
    _running = true;
    _started = Clocks::steady();
    _failure.clear();
    _failed.clear();
    _said.clear();
    _thread =
        std::jthread([this, targets = std::move(targets), roots = std::move(roots)] {
          // A build that cannot take the lock fails, naming why, rather than ending the
          // run as an exception leaving a thread would.
          try {
            const FileLock lock(_lock_file);
            bool first = true;
            // A view from a folder the build reads no views from, as a project in a
            // repository of its own, has a target once a configure reads its folder from
            // mounted-views, which a build of the library's target runs.
            const std::string library = std::format("{}{}", view_target, library_view);
            for (const std::string &target : targets) {
              if (mount(target, roots))
                Shell::run(command(library, std::exchange(first, false)));
              if (!built(target))
                continue;
              if (folders_checked(first))
                first = false;
              if (Shell::run(command(target, std::exchange(first, false))) != 0)
                _failed.push_back(target);
            }
            // Under the lock still, as the next build in this tree, another run's, writes
            // its own lines over these once it is let go (A02).
            if (!first)
              _said = Files::text(_log_file);
          } catch (const std::exception &failure) {
            _failure = failure.what();
            _failed = targets;
          }
          _finished = true;
          _running = false;
        });
  }
  bool running() const {
    return _running;
  }
  // Whether it runs, or ended with no done() since: a build that ends just after done()
  // asked is read before the next starts, as start() clears what it failed on. The
  // thread marks it finished before it stops running, so one of the two is always seen.
  bool busy() const {
    return _running || _finished;
  }
  // Once, as it ends: whether every target built.
  std::optional<bool> done() {
    if (!_finished.exchange(false))
      return std::nullopt;
    return _failed.empty();
  }
  // The targets that failed, read once done said so.
  const std::vector<std::string> &failed() const {
    return _failed;
  }
  std::string said() const {
    return _failure.empty() ? _said : _failure;
  }
  std::chrono::duration<double> took() const {
    return Clocks::steady() - _started;
  }

private:
  // Whether the build has the target: a view's only while the build lists the view, as
  // it read the folders last, which a target built before it may have done again.
  bool built(std::string_view target) const {
    if (!target.starts_with(view_target))
      return true;
    const std::vector<std::filesystem::path> views = lines_of(_views_file);
    return std::ranges::find(views, target.substr(view_target.size())) != views.end();
  }

  // Writes the folder of the view the target builds into mounted-views, a line, as run.sh
  // writes the folder of one it starts; whether it wrote. The tree holds one view of each
  // name, so it takes the place of a folder of its name there, as a second checkout of
  // one repository does the first's. A view the build reads from its own folders,
  // projects/ or src/, has no line to take, so none is written for it, and the lines of
  // folders gone, as a test's, go as the file is written.
  bool mount(std::string_view target, std::span<const Live::Root> roots) const {
    const auto view = std::ranges::find_if(roots, [&](const Live::Root &root) {
      return target == std::format("{}{}", view_target, root.first);
    });
    if (view == roots.end())
      return false;
    const std::filesystem::path folder =
        std::filesystem::absolute(view->second).lexically_normal();
    const std::vector<std::filesystem::path> mounted = lines_of(_mounted_file);
    const auto named = [&](const std::filesystem::path &line) {
      return line.filename() == folder.filename();
    };
    if (built(target) && std::ranges::none_of(mounted, named))
      return false;
    std::vector<std::filesystem::path> kept = mounted;
    std::erase_if(kept, [&](const std::filesystem::path &line) {
      std::error_code unread;
      return (named(line) && line != folder) ||
             !std::filesystem::is_directory(line, unread);
    });
    if (std::ranges::find(kept, folder) == kept.end())
      kept.push_back(folder);
    if (kept == mounted)
      return false;
    std::string text;
    for (const std::filesystem::path &line : kept)
      text.append(line.generic_string()).append("\n");
    Files::save(_mounted_file, text);
    return true;
  }

  // Runs cmake's check of the folders it lists before a build of Visual Studio's; whether
  // it ran, and so wrote to the log. MSBuild has read its projects by the time the check
  // runs inside the build. So the build that finds a node made builds nothing of it, and
  // the one that finds a node gone still builds it, and fails. Checked first, cmake
  // writes the projects anew as the build starts. Only Visual Studio's generators write
  // the list of stamps: Ninja and make read their files again once cmake rewrote them.
  bool folders_checked(bool first) const {
    const std::filesystem::path files = _build / "CMakeFiles";
    const std::filesystem::path check = files / "VerifyGlobs.cmake";
    std::error_code unread;
    if (!std::filesystem::exists(files / "generate.stamp.list", unread) ||
        !std::filesystem::exists(check, unread))
      return false;
    Shell::run(std::format(R"("{}" -P "{}" {} "{}" 2>&1)",
                           VP_CMAKE_COMMAND,
                           check.string(),
                           first ? ">" : ">>",
                           _log_file.string()));
    return true;
  }

  // --parallel with a count: with none, Unix Makefiles get make -j, which starts every
  // compile at once, as every module after an engine header changed (A03). The machine's
  // threads, near what Ninja starts by default. --config names this build's own: Visual
  // Studio's generator holds every configuration in one tree and builds Debug when none
  // is named, which in a release tree is a build of code no run of it reads.
  std::string command(std::string_view target, bool first) const {
    constexpr std::string_view config = VP_BUILD_CONFIG;
    return std::format(R"("{}" --build "{}" --target {}{} --parallel {} {} "{}" 2>&1)",
                       VP_CMAKE_COMMAND,
                       _build.string(),
                       target,
                       config.empty() ? std::string()
                                      : std::format(" --config {}", config),
                       std::max(std::thread::hardware_concurrency(), 1u),
                       first ? ">" : ">>",
                       _log_file.string());
  }

  const std::filesystem::path _build;
  const std::filesystem::path _log_file;
  const std::filesystem::path _lock_file;
  const std::filesystem::path _views_file;
  const std::filesystem::path _mounted_file;
  std::chrono::steady_clock::time_point _started{};
  std::atomic<bool> _running{false};
  std::atomic<bool> _finished{false};
  // The thread's, read once _finished says it is done.
  std::vector<std::string> _failed;
  std::string _failure;
  std::string _said; // what the targets printed, as the log file held it then
  std::jthread _thread;
};

// A view's folder as a scan finds it, two numbers that move as it does: what its build
// reads, and its manifests, which only the view reads.
struct Seen {
  std::size_t inputs = 0;
  std::size_t manifests = 0;
};

// inputs: the path of each file and folder in it, so one made, moved or gone moves it,
// and when each file was last written. A name that starts with . is no node's and builds
// nothing, as the loader and the build skip it, so what a part keeps there, as the graph
// its layout, starts no build. Nor does a manifest's text, which the build only finds,
// never reads, so an edit a line saves into it, as param set's, starts none. manifests:
// when each was last written, so one a person or another program writes is read again,
// with no build (V00). A folder's own time moves with every file made in it, a save's
// temp too, so it counts for nothing. Summed, as a folder lists its files in no order the
// system promises. Names are read as the system holds them: on Windows, one the narrow
// encoding cannot hold would throw out of the scan and end the run. One walk for both, as
// frames wait on it.
class Walk {
public:
  explicit Walk(const std::filesystem::path &folder) : _entry(folder, _gone) {}

  // Goes on till the folder is walked, or till that time. Whether it is walked.
  bool go(std::chrono::steady_clock::time_point until) {
    const std::filesystem::path manifest(manifest_file);
    for (; _entry != std::filesystem::recursive_directory_iterator();
         _entry.increment(_gone)) {
      if (Clocks::steady() >= until)
        return false;
      const std::filesystem::path name = _entry->path().filename();
      if (name.native().starts_with('.')) {
        _entry.disable_recursion_pending();
        continue;
      }
      const std::size_t path = std::filesystem::hash_value(_entry->path());
      const std::size_t time =
          _entry->is_regular_file(_gone)
              ? std::hash<std::filesystem::file_time_type::rep>{}(
                    _entry->last_write_time(_gone).time_since_epoch().count())
              : 0;
      if (name == manifest) {
        _seen.inputs += path;
        _seen.manifests += path ^ time;
      } else {
        _seen.inputs += path ^ time;
      }
    }
    return true;
  }
  const Seen &seen() const {
    return _seen;
  }

private:
  std::error_code _gone; // a file an editor is replacing may vanish mid-scan
  std::filesystem::recursive_directory_iterator _entry;
  Seen _seen;
};

Seen seen_in(const std::filesystem::path &folder) {
  Walk walk(folder);
  walk.go(std::chrono::steady_clock::time_point::max());
  return walk.seen();
}

// When a view was last made, moved or gone in one of the folders, the newest: each
// folder's own time, not its files', which each view's own scan watches. A project hosted
// from its own repository makes that repository such a folder, where a log or a save may
// be written all the time, and every failed build would then seem to have met files
// moving, and build again, never saying why.
std::filesystem::file_time_type listed(std::span<const std::filesystem::path> folders) {
  // Not file_time_type{}: libstdc++ puts the file clock's epoch in the year 2174.
  auto time = std::filesystem::file_time_type::min();
  for (const std::filesystem::path &folder : folders)
    time = std::max(time, written(folder));
  return time;
}

// When a folder in a view's folder, or that folder, was last written, the newest: a file
// or folder made, renamed or removed in one moves it. A node made and removed again while
// a build ran leaves seen_in() as it was, but not this, so a build that failed on it is
// not taken for one that failed on files that stayed. A save's temp moves it too, so it
// starts no build; it only tells whether files moved under one. Names that start with .
// are passed by, as seen_in() passes them.
std::filesystem::file_time_type folders_written(const std::filesystem::path &folder) {
  auto newest = written(folder);
  std::error_code gone; // a folder removed mid-scan
  for (auto entry = std::filesystem::recursive_directory_iterator(folder, gone);
       entry != std::filesystem::recursive_directory_iterator();
       entry.increment(gone)) {
    if (entry->path().filename().native().starts_with('.')) {
      entry.disable_recursion_pending();
      continue;
    }
    if (entry->is_directory(gone))
      newest = std::max(newest, written(entry->path()));
  }
  return newest;
}

} // namespace

struct Live::Scan {
  // A view watched: built once what its build reads was seen alike twice, as built_from;
  // none while no build made it. And folders_written() as the last build began. Its
  // manifests as the view last read them, read again once seen alike twice too.
  struct View {
    std::string name;
    std::filesystem::path folder;
    std::optional<std::size_t> built_from;
    std::size_t pending = 0;
    std::filesystem::file_time_type folders_from = std::filesystem::file_time_type::min();
    std::size_t manifests_from = 0;
    std::size_t manifests_pending = 0;
    std::optional<Walk> walk; // this scan's, till every view's is whole
    bool walked = false;
  };

  Scan(const std::vector<Root> &roots, const std::filesystem::path &build)
      : builder(build, build_log), read(lines_of(build / VP_READ_FILE)),
        engine(lines_of(build / VP_ENGINE_SOURCES_FILE)),
        engine_said(written(build / VP_ENGINE_FILE)) {
    // One the build made last from another folder of its name builds at once, as a view
    // hosted after the start does, so its nodes do not wait for their own code for good.
    for (const Root &root : roots) {
      const Seen seen = seen_in(root.second);
      views.push_back({.name = root.first,
                       .folder = root.second,
                       .built_from = built_elsewhere(build, root)
                                         ? std::nullopt
                                         : std::optional(seen.inputs),
                       .pending = seen.inputs,
                       .manifests_from = seen.manifests,
                       .manifests_pending = seen.manifests});
    }
  }

  // Goes on with this scan's walks, till that time. Whether every view's is whole.
  bool walk(std::chrono::steady_clock::time_point until) {
    return std::ranges::all_of(views, [&](View &view) {
      if (view.walked)
        return true;
      if (!view.walk)
        view.walk.emplace(view.folder);
      return view.walked = view.walk->go(until);
    });
  }

  // Each view whose build inputs were seen alike twice, not as it was built, goes into
  // the build, its manifests with it, as the swap after it reads them; one whose
  // manifests alone were is read again, with no build. Whether a view goes that no build
  // made yet.
  bool settle(std::vector<std::string> &going, std::vector<Root> &roots) {
    bool unmade = false;
    for (View &view : views) {
      const Seen seen = view.walk->seen();
      view.walk.reset();
      view.walked = false;
      if (seen.inputs != view.built_from && seen.inputs == view.pending) {
        unmade = unmade || !view.built_from;
        view.built_from = seen.inputs;
        view.manifests_from = seen.manifests;
        going.push_back(view.name);
        roots.emplace_back(view.name, view.folder);
      } else if (seen.manifests != view.manifests_from &&
                 seen.manifests == view.manifests_pending) {
        view.manifests_from = seen.manifests;
        if (std::ranges::find(reread, view.name) == reread.end())
          reread.push_back(view.name);
      }
      view.pending = seen.inputs;
      view.manifests_pending = seen.manifests;
    }
    return unmade;
  }

  // Once a scan, as a build reads none of them.
  void notice_engine() {
    for (const std::filesystem::path &file : engine)
      if (const auto time = written(file); time > engine_said) {
        engine_said = time;
        engine_change = file;
      }
  }

  std::vector<View> views;
  Builder builder;
  const std::vector<std::filesystem::path> read;   // as the build lists them
  std::filesystem::file_time_type read_from;       // listed() as the last build began
  const std::vector<std::filesystem::path> engine; // as the build lists them
  std::filesystem::file_time_type engine_said;     // the newest engine file's, once said
  std::filesystem::path engine_change;
  std::vector<std::string> failed; // the views the last build failed on
  bool retried = false;            // the last build failed unsettled: this one may not
  std::vector<std::string> built;  // the views the last build was for
  std::vector<std::string>
      reread; // whose manifests alone moved, till reread() takes them
  std::chrono::steady_clock::time_point next_scan{};
};

Live::Live(std::vector<Root> roots, const std::filesystem::path &build)
    : _scan(std::make_unique<Scan>(roots, build)) {}

Live::~Live() = default;

Live::Build Live::poll() {
  Scan &scan = *_scan;
  const auto now = Clocks::steady();
  Build build = Build::none;
  // The end of a build is read before the next starts, which clears what it failed on.
  if (scan.builder.done()) {
    // A view closed or renamed while it built is gone, and so is its failure; one that
    // failed while files changed under a view, or in a folder the build reads views
    // from, as a line renames them, may have failed on a file gone mid-build, as the
    // build reads every view's folders, so it builds again once they settle, and its
    // failure is said once it fails on files that stayed. Files that came and went, the
    // view as it began again, moved too. It builds again so once in a row: a build that
    // fails again says its failure, as every edit typed saves its project's manifest, so
    // a person editing all through a failing build would never see it.
    const bool moved =
        !scan.retried && (listed(scan.read) != scan.read_from ||
                          std::ranges::any_of(scan.views, [](const Scan::View &view) {
                            return seen_in(view.folder).inputs != view.built_from ||
                                   folders_written(view.folder) != view.folders_from;
                          }));
    scan.failed.clear();
    for (const std::string &target : scan.builder.failed()) {
      if (target == engine_target)
        continue;
      const std::string name = target.substr(view_target.size());
      const auto view = std::ranges::find(scan.views, name, &Scan::View::name);
      if (view == scan.views.end())
        continue;
      scan.failed.push_back(name);
      if (moved)
        view->built_from.reset();
    }
    build = scan.failed.empty() ? Build::succeeded
            : moved             ? Build::unsettled
                                : Build::failed;
    scan.retried = build == Build::unsettled;
  }
  if (build == Build::none && now >= scan.next_scan && !scan.builder.busy() &&
      scan.walk(now + scan_slice)) {
    scan.next_scan = now + scan_interval;
    scan.notice_engine();
    std::vector<std::string> built;
    std::vector<Root> roots;
    const bool unmade = scan.settle(built, roots); // a view no build made yet
    std::vector<std::string> targets;
    for (const std::string &name : built)
      targets.push_back(std::format("{}{}", view_target, name));
    // A view no build made yet has a target only once the build read the folders again,
    // which a build of a target it knows does first, as the library's.
    if (const std::string library = std::format("{}{}", view_target, library_view);
        unmade && std::ranges::find(targets, library) == targets.end())
      targets.insert(targets.begin(), library);
    if (!targets.empty()) {
      scan.built = std::move(built);
      scan.read_from = listed(scan.read);
      for (Scan::View &view : scan.views)
        view.folders_from = folders_written(view.folder);
      scan.builder.start(std::move(targets), std::move(roots));
      build = Build::started;
    }
  }
  return build;
}

const std::vector<std::string> &Live::failed() const {
  return _scan->failed;
}

const std::vector<std::string> &Live::built() const {
  return _scan->built;
}

std::vector<std::string> Live::targets() const {
  std::vector<std::string> targets;
  for (const Scan::View &view : _scan->views)
    targets.push_back(std::format("{}{}", view_target, view.name));
  return targets;
}

std::filesystem::path Live::engine_changed() {
  return std::exchange(_scan->engine_change, {});
}

std::vector<std::string> Live::reread() {
  return std::exchange(_scan->reread, {});
}

bool Live::building() const {
  return _scan->builder.running();
}

std::string Live::said() const {
  return _scan->builder.said();
}

// The folders as the compilers name the files in them, from the root, ending in a
// separator, so a folder's name is never taken for the start of a longer one's.
std::string Live::errors() const {
  std::vector<std::string> folders;
  for (const Scan::View &view : _scan->views) {
    std::error_code unread;
    const std::filesystem::path real =
        std::filesystem::weakly_canonical(view.folder, unread);
    folders.push_back(((unread ? std::filesystem::absolute(view.folder) : real) / "")
                          .lexically_normal()
                          .string());
  }
  return first_errors(said(), folders, std::filesystem::current_path());
}

std::chrono::duration<double> Live::took() const {
  return _scan->builder.took();
}

// A view watched already keeps its times; one new to it builds at the next scans, as its
// files were never seen built.
void Live::watch(const std::vector<Root> &roots) {
  std::vector<Scan::View> views;
  for (const auto &[name, folder] : roots) {
    const auto was = std::ranges::find(_scan->views, folder, &Scan::View::folder);
    if (was != _scan->views.end()) {
      views.push_back(std::move(*was));
      continue;
    }
    const Seen seen = seen_in(folder);
    views.push_back({.name = name,
                     .folder = folder,
                     .pending = seen.inputs,
                     .manifests_from = seen.manifests,
                     .manifests_pending = seen.manifests});
  }
  _scan->views = std::move(views);
}

struct Restart::State {
  State(Commands &port, const Log &said, const std::filesystem::path &build)
      : commands(port), log(said), builder(build, restart_log) {}

  Commands &commands;
  const Log &log;
  Builder builder;
  bool asked = false;
  bool building = false;
};

namespace {

// The views of targets, by name, as a line names them.
std::string views_of(const std::vector<std::string> &targets) {
  std::string names;
  for (const std::string &target : targets)
    names.append(names.empty() ? "" : ", ").append(target.substr(view_target.size()));
  return names;
}

std::string refusal(const std::vector<std::string_view> &held) {
  std::string text = "quit restart would lose what nodes hold, so the run goes on:";
  for (const std::string_view line : held)
    text.append("\n").append(line);
  return text;
}

} // namespace

Restart::Restart(Commands &commands, const Log &log, const std::filesystem::path &build)
    : _state(std::make_unique<State>(commands, log, build)) {
  // Never removed: the runtime keeps this past the port, as the run's end waits for a
  // build it runs.
  commands.add("quit restart",
               "builds vulpen and ends the run for the new vulpen, "
               "which replays the edits the views' files do not hold, "
               "keeps the current view and counts on from this frame; "
               "refused while a node holds work, as quit is, and a "
               "build that fails ends nothing",
               *this);
}

Restart::~Restart() = default;

bool Restart::asked() const {
  return _state->asked;
}

bool Restart::building() const {
  return _state->builder.running();
}

bool Restart::ready(const Live *live) {
  State &state = *_state;
  if (!state.asked)
    return false;
  if (!state.building) {
    if (!live || !live->building()) {
      std::vector<std::string> targets{std::string(engine_target)};
      if (live)
        std::ranges::copy(live->targets(), std::back_inserter(targets));
      state.builder.start(std::move(targets));
      state.building = true;
    }
    return false;
  }
  if (!state.builder.done())
    return false;
  state.asked = state.building = false;
  const std::vector<std::string> &failed = state.builder.failed();
  const bool built = std::ranges::find(failed, engine_target) == failed.end();
  const std::vector<std::string_view> held = state.commands.holding();
  if (!built)
    state.log.write(Level::error,
                    Tag::mod,
                    "quit restart: the build failed, so the run goes on\n" +
                        state.builder.said());
  else if (!held.empty())
    state.log.write(Level::error, Tag::run, refusal(held));
  else
    state.log.write(
        failed.empty() ? Level::info : Level::warn,
        Tag::run,
        std::format("quit restart: built in {:.2f} s; the new vulpen runs on{}",
                    state.builder.took().count(),
                    failed.empty() ? std::string()
                                   : std::format(", though {} failed to build, which its "
                                                 "nodes then name\n{}",
                                                 views_of(failed),
                                                 state.builder.said())));
  return built && held.empty();
}

void Restart::command(Call &call) {
  if (const std::vector<std::string_view> held = _state->commands.holding();
      !held.empty())
    throw std::runtime_error(refusal(held));
  call.reply(_state->asked ? "vulpen builds already; the run restarts once it is built"
                           : "vulpen builds; the run restarts once it is built, and goes "
                             "on as it is if the build fails");
  _state->asked = true;
}

} // namespace VP
