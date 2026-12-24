#include "contracts/GitStatus.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Poll.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "For there is nothing hid, which shall not be manifested; neither was any thing kept
// secret, but that it should come abroad." Mark 4:22

// Beside the part's own manifest, as changes keeps its diff there (RP02): dotted, so no
// view lists it and git ignores it.
constexpr std::string_view kept = ".vulpen/git-status";
// A reading not written this long after is named in the log, as the script's own errors
// go nowhere a person reads (A02); it is still taken if it comes, as git on a machine
// busy compiling may take longer. Twice that long after, it is given up, so a reading
// that never comes, as a script that ended with nothing written, stops no mark for long:
// the next starts as after one that ended. The script stops each git it runs past a
// minute, so the readings left running stay few (A03).
constexpr auto written_within = std::chrono::seconds(30);
constexpr auto given_up_after = 2 * written_within;
// Not git status, which the changes part's git runs as typed, git printing it.
constexpr std::string_view usage = "git marks";
// What a row of a reading starts with, as the script writes them.
constexpr std::string_view changed_word = "changed";
constexpr std::string_view untracked_word = "untracked";
constexpr std::string_view error_word = "error";

// git marks: what git says of the files a remote lacks, in the repositories holding the
// views vulpen hosts, for the parts that mark them. git runs apart through the process
// port, as diff runs it, so no frame waits on it and vulpen gains no port for it (V05).
// The part sends git marks itself, two seconds after a reading ends while a person is
// there, and half a minute after one with nobody there, as Poll says; a reading
// that cannot start is named in the log once and stops them, until the line comes again
// or the part binds anew, and one late is named once, until a reading comes, and waited
// for a while, the line starting another meanwhile.
class GitStatus final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::filesystem::path folder(node.folder());
    _program = node.param<std::string>("program");
    _script = (folder / node.param<std::string>("script")).lexically_normal().string();
    _name = node.name();
    _view = node.view_name();
    _kept = (folder / kept).lexically_normal();
    _written = (_kept / _name).string();
    _watched = node.file(_written);
    _status = &node.output<VP_VIEW::GitStatus>("status");
    _read = node.command(
        usage,
        "reads git anew, apart, for the files a remote lacks in the repositories holding "
        "the views vulpen hosts: changed, as edited, staged or committed since a remote "
        "took them, or untracked; it reads every two seconds alone, "
        "and every 30 once no input came for a minute");
    _stopped = false;
  }

  void command(VP::Call &call) override {
    if (_waiting && !_late) {
      call.reply("git reads already; what it says shows once it ends");
      return;
    }
    std::vector<std::string> arguments{_script, _written};
    hosted(call, "", arguments);
    start(call, arguments);
    _waiting = true;
    _asked = std::chrono::steady_clock::now();
    const auto marked = [&](VP_VIEW::GitMark mark) {
      return std::ranges::count(_status->marked, mark, &Marked::value_type::second);
    };
    call.reply(std::format("started git on the repositories holding {} views; the last "
                           "reading found {} files and folders changed, {} untracked",
                           arguments.size() - 2,
                           marked(VP_VIEW::GitMark::changed),
                           marked(VP_VIEW::GitMark::untracked)));
  }

  // What a reading wrote, once its file changes, and the next once one is due after it,
  // so one reads at a time. By the wall's clock, not the frame's: git takes the time it
  // takes, and a run faster than its rate would start it as often as frames go by.
  void cook(VP::Cook &frame) override {
    const auto now = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(now.time_since_epoch()).count();
    _poll.hear(frame.input(), seconds);
    if (const std::uint64_t read = frame.files().version(_watched); read != _taken) {
      _taken = read;
      take(frame, frame.files().text(_watched));
      if (std::exchange(_waiting, false))
        _poll.read(seconds);
      if (std::exchange(_late, false))
        frame.log(VP::Level::info,
                  std::format("{}: the late reading came, so the marks go on", usage));
    }
    if (_waiting && now - _asked >= given_up_after) {
      _waiting = false;
      _poll.read(seconds);
    } else if (_waiting && now - _asked >= written_within && !std::exchange(_late, true))
      frame.log(
          VP::Level::error,
          std::format("{}: {} {} wrote nothing in {} s; its reading is taken if it "
                      "comes, and given up in {} s, for another; run it by hand to see "
                      "why",
                      usage,
                      _program,
                      _script,
                      written_within.count(),
                      (given_up_after - written_within).count()));
    if (!_waiting && !_stopped && _poll.due(seconds))
      frame.commands().send(std::format("{}: {}", _view, usage));
  }

  using Marked = std::vector<std::pair<std::string, VP_VIEW::GitMark>>;

  // A row a file or a folder a remote lacks, as `changed PATH` or `untracked PATH`, or
  // `error TEXT` for a repository git could not read, which the log names as it changes;
  // handed on, sorted, only as it differs, so the parts marking it mark anew only then.
  void take(VP::Cook &frame, std::string_view text) {
    Marked marked;
    std::string errors;
    for (const auto line : std::views::split(text, '\n')) {
      const std::string_view row(line.begin(), line.end());
      const std::size_t blank = std::min(row.find(' '), row.size());
      const std::string_view word = row.substr(0, blank);
      const std::string_view rest = row.substr(std::min(blank + 1, row.size()));
      if (word == changed_word || word == untracked_word)
        marked.emplace_back(rest,
                            word == changed_word ? VP_VIEW::GitMark::changed
                                                 : VP_VIEW::GitMark::untracked);
      else if (word == error_word)
        errors.append(errors.empty() ? "" : "; ").append(rest);
    }
    std::ranges::sort(marked);
    if (marked != _status->marked) {
      _status->marked = std::move(marked);
      ++_status->changes;
    }
    if (std::exchange(_errors, errors) != errors && !errors.empty())
      frame.log(VP::Level::error, std::format("{}: {}", usage, errors));
  }

  // The folder of a view and of each view it hosts, down the views hosted, the start
  // view's first, as git reads the repositories holding them.
  static void
  hosted(const VP::Call &call, std::string_view name, std::vector<std::string> &folders) {
    const VP::View *const view = call.view(name);
    if (!view || view->file.empty())
      return;
    const std::string folder = view->file.parent_path().lexically_normal().string();
    if (std::ranges::find(folders, folder) != folders.end())
      return; // as a view hosts one that hosts it back, which never ends otherwise
    folders.push_back(folder);
    for (const VP::Child &child : view->children)
      hosted(call, child.name, folders);
  }

  // A script or a program that cannot start stops the readings, so the log names it once
  // rather than at every reading (A02).
  void start(VP::Call &call, const std::vector<std::string> &arguments) {
    _stopped = true;
    if (std::error_code none; !std::filesystem::is_regular_file(_script, none))
      throw std::runtime_error(std::format(
          "script {} names no file; `{}: param set {} script <path>` names one",
          _script,
          _view,
          _name));
    if (std::error_code none; !std::filesystem::is_directory(_kept, none))
      call.files().make(_kept.string());
    try {
      call.processes().start(_program, arguments);
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(
          std::format("{}; `{}: param set {} program <name>` names another",
                      failure.what(),
                      _view,
                      _name));
    }
    _stopped = false;
  }

  std::string _program;
  std::string _script;
  std::string _name;
  std::string _view; // the one it runs in, where its own lines go
  std::filesystem::path _kept;
  std::string _written; // where the script writes a reading
  VP::File _watched;
  VP_VIEW::GitStatus *_status = nullptr;
  VP::Command _read;
  // The version of the reading's file taken last, none before the first; the errors it
  // named; whether a reading goes on, since when, and whether one was late since a
  // reading last came; when the next is due; whether the readings stopped.
  std::optional<std::uint64_t> _taken;
  std::string _errors;
  bool _waiting = false;
  bool _late = false;
  std::chrono::steady_clock::time_point _asked;
  Poll _poll;
  bool _stopped = false;
};

} // namespace

VP_OPERATOR(GitStatus);
