#include "runtime/Operator.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

// "Search me, O God, and know my heart: try me, and know my thoughts:" Psalm 139:23

// Beside the part's own manifest, as the agent keeps its mailboxes there (RP02): dotted,
// so the file port's saves there never make the views list their files anew. The diff
// stays, so the editor holding it rereads it at the next diff; the mark that it is
// written goes as soon as it is seen.
constexpr std::string_view kept = ".vulpen/changes";
constexpr std::string_view diff_name = "changes.diff";
constexpr std::string_view done_name = "written";
// Within a tenth of a second the diff shows once git ends; a frame between looks lists
// nothing (CPP10).
constexpr auto look_every = std::chrono::milliseconds(100);
// A diff not written this long after is taken as never started, as the script's own
// errors go nowhere a person reads (A02).
constexpr auto written_within = std::chrono::seconds(30);
constexpr std::size_t files_listed =
    40; // in the terminal; the editor shows them all (A03)

// diff: what changed since the last commit, as git says it, in the terminal and the
// editor. git runs apart through the process port, as view export's build does, so no
// frame waits on it and vulpen gains no port for it (V05). The diff is read, never kept
// in the session log's edits, as it changes nothing.
class Changes final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::filesystem::path folder(node.folder());
    _program = node.param<std::string>("program");
    _script = (folder / node.param<std::string>("script")).lexically_normal().string();
    _kept = (folder / kept).lexically_normal();
    _name = node.name();
    _diff = node.command(
        "diff [<file>...]",
        "shows what changed since the last commit, staged or not, new files whole: each "
        "file changed as path:row in the terminal, which a press jumps to, and the whole "
        "diff in the editor; with files or folders, only theirs");
  }

  void command(VP::Call &call) override {
    if (std::error_code none; !std::filesystem::is_regular_file(_script, none))
      throw std::runtime_error(
          std::format("script {} names no file; `: param set {} script <path>` names one",
                      _script,
                      _name));
    if (std::error_code none; !std::filesystem::is_directory(_kept, none))
      call.files().make(_kept.string());
    else if (written(call.files()))
      call.files().remove(path(done_name));
    std::vector<std::string> arguments{
        _script, path(diff_name), path(done_name), call.resolved(".")};
    for (const std::string_view file : call.arguments())
      arguments.push_back(call.resolved(file));
    try {
      call.processes().start(_program, arguments);
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(std::format(
          "{}; `: param set {} program <name>` names another", failure.what(), _name));
    }
    _asked = std::chrono::steady_clock::now();
    _waiting = true;
    call.reply("started git diff; the files it changed list here once it ends");
  }

  void cook(VP::Cook &frame) override {
    const auto now = std::chrono::steady_clock::now();
    if (!_waiting || now - _looked < look_every)
      return;
    _looked = now;
    if (written(frame.files()))
      return show(frame);
    if (now - _asked < written_within)
      return;
    _waiting = false;
    frame.log(VP::Level::error,
              std::format("diff: {} {} wrote nothing in {} s; run it by hand to see why",
                          _program,
                          _script,
                          written_within.count()));
  }

  // The rows before the first blank one name the files changed, one a row; the editor
  // shows the whole diff.
  void show(VP::Cook &frame) {
    _waiting = false;
    frame.files().remove(path(done_name));
    const std::string text = frame.files().read(path(diff_name));
    std::size_t listed = 0;
    for (std::size_t at = 0; at < text.size() && listed <= files_listed;) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      const std::string_view row = std::string_view(text).substr(at, end - at);
      if (row.empty())
        break;
      std::cout << (listed++ < files_listed ? row : "and more, in the editor") << '\n';
      at = end + 1;
    }
    std::cout.flush();
    if (text.find('\n') + 1 < text.size())
      frame.commands().send(std::format("open {}", path(diff_name)));
  }

  bool written(VP::FilePort &files) const {
    const std::vector<std::string> names = files.list(_kept.string());
    return std::ranges::find(names, done_name) != names.end();
  }

  std::string path(std::string_view name) const {
    return (_kept / name).string();
  }

  std::string _program;
  std::string _script;
  std::filesystem::path _kept;
  std::string _name;
  VP::Command _diff;
  bool _waiting = false;
  std::chrono::steady_clock::time_point _asked;
  std::chrono::steady_clock::time_point _looked;
};

} // namespace

VP_OPERATOR(Changes);
