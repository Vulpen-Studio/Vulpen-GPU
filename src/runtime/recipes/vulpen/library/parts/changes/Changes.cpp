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
// so the file port's saves there never make the views list their files anew. What a
// line's script wrote stays, so the editor holding it rereads it at the next; the mark
// that it is written goes as soon as it is seen.
constexpr std::string_view kept = ".vulpen/changes";
constexpr std::string_view diff_name = "changes.diff";
constexpr std::string_view done_name = "written";
constexpr std::string_view git_name = "git.txt";
constexpr std::string_view git_done_name = "git-written"; // holds how git ended
// Within a tenth of a second what a script wrote shows once it ends; a frame between
// looks lists nothing (CPP10).
constexpr auto look_every = std::chrono::milliseconds(100);
// A diff not written this long after is taken as never started, as the script's own
// errors go nowhere a person reads (A02); a git line, as a push may take minutes, past
// the ten the script stops it at.
constexpr auto written_within = std::chrono::seconds(30);
constexpr auto git_within = std::chrono::seconds(11 * 60);
constexpr std::size_t files_listed =
    40; // in the terminal; the editor shows them all (A03)
constexpr std::size_t git_rows =
    60; // of what git said; the editor shows it all past them

// diff: what changed since the last commit, as git says it, in the terminal and the
// editor; git: any git line, in the repository of the folder the prompt shows, as in a
// shell there, so a person manages the repository from vulpen. git runs apart through
// the process port, as view export's build does, so no frame waits on it and vulpen
// gains no port for it (V05), one diff and one git at a time, as each has one file of
// what it said. diff names each file from where vulpen started, as the terminal counts a
// path pressed. Neither is kept in the session log's edits, as neither changes the
// graph (V08): a replay never runs git again, and undo leaves what git did.
class Changes final : public VP::Operator {
  // A line's script running apart: the files it writes, how long it may take, and
  // whether it runs, the words it ran, since when, and when its mark was looked for.
  struct Run {
    std::string_view out;
    std::string_view done;
    std::chrono::seconds within;
    bool waiting = false;
    std::string words;
    std::chrono::steady_clock::time_point asked;
    std::chrono::steady_clock::time_point looked;
  };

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
    _git = node.command(
        "git <value>...",
        "runs git in the repository of the folder the prompt shows, as in a shell there, "
        "quotes keeping words together, and prints what it said once it ends, past 60 "
        "rows its first 2 MB in the editor; undo leaves what it changed. An editor it "
        "would open takes the message git proposes, so commit needs -m; it asks no "
        "password, so a push needs git's own credentials set up");
  }

  void command(VP::Call &call) override {
    if (std::error_code none; !std::filesystem::is_regular_file(_script, none))
      throw std::runtime_error(
          std::format("script {} names no file; `: param set {} script <path>` names one",
                      _script,
                      _name));
    const bool git = call.is(_git);
    Run &run = git ? _git_run : _diff_run;
    if (run.waiting)
      throw std::runtime_error(
          git ? std::format("git {} still runs; what it says prints here once it ends",
                            run.words)
              : std::string("diff still runs; the files it changed list here once it "
                            "ends"));
    if (std::error_code none; !std::filesystem::is_directory(_kept, none))
      call.files().make(_kept.string());
    else if (written(call.files(), run.done))
      call.files().remove(path(run.done));
    try {
      call.processes().start(_program, script_words(call, run, git));
    } catch (const std::runtime_error &failure) {
      throw std::runtime_error(std::format(
          "{}; `: param set {} program <name>` names another", failure.what(), _name));
    }
    run.asked = std::chrono::steady_clock::now();
    run.waiting = true;
    call.reply(git ? std::format("started git {}; what it says prints here once it ends",
                                 run.words)
                   : "started git diff; the files it changed list here once it ends");
  }

  // The script's words for a line, as changes.py takes them, and the line's own words,
  // which the run keeps: git's whole, to run in the prompt's folder; diff's the files it
  // names, from that folder.
  std::vector<std::string> script_words(VP::Call &call, Run &run, bool git) const {
    run.words.clear();
    for (const std::string_view word : call.arguments())
      run.words.append(run.words.empty() ? "" : " ").append(word);
    if (git)
      return {
          _script, "git", path(run.out), path(run.done), call.resolved("."), run.words};
    std::vector<std::string> words{_script,
                                   path(run.out),
                                   path(run.done),
                                   std::filesystem::current_path().string(),
                                   call.resolved(".")};
    for (const std::string_view file : call.arguments())
      words.push_back(call.resolved(file));
    return words;
  }

  void cook(VP::Cook &frame) override {
    look(frame, _diff_run);
    look(frame, _git_run);
  }

  // Whether the script of the line wrote its mark, each tenth of a second while it runs:
  // then what it wrote shows; past its time, the log says it wrote nothing.
  void look(VP::Cook &frame, Run &run) {
    const auto now = std::chrono::steady_clock::now();
    if (!run.waiting || now - run.looked < look_every)
      return;
    run.looked = now;
    const bool git = &run == &_git_run;
    if (written(frame.files(), run.done)) {
      run.waiting = false;
      const std::string ended = frame.files().read(path(run.done));
      frame.files().remove(path(run.done));
      return git ? show_git(frame, ended) : show_diff(frame);
    }
    if (now - run.asked < run.within)
      return;
    run.waiting = false;
    frame.log(VP::Level::error,
              std::format("{}: {} {} wrote nothing in {} s; run it by hand to see why",
                          git ? "git" : "diff",
                          _program,
                          _script,
                          run.within.count()));
  }

  // The rows before the first blank one name the files changed, one a row; the editor
  // shows the whole diff.
  void show_diff(VP::Cook &frame) {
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
      frame.commands().send(std::format("open {}", VP::quoted(path(diff_name))));
  }

  // What git said, a row each line, the first git_rows of it past them and the whole in
  // the editor; then how it ended, which the mark holds: a line past tense, or a warning
  // naming git's code, so a failure stands out (A02).
  void show_git(VP::Cook &frame, std::string_view ended) {
    const std::string text = frame.files().read(path(git_name));
    std::size_t rows = 0;
    for (std::size_t at = 0; at < text.size(); ++rows) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      if (rows < git_rows)
        std::cout << std::string_view(text).substr(at, end - at) << '\n';
      at = end + 1;
    }
    if (rows > git_rows)
      std::cout << std::format("and {} more rows, in the editor\n", rows - git_rows);
    const std::string_view code = ended.substr(0, ended.find_first_of("\r\n"));
    if (code == "0")
      std::cout << std::format("ran git {}\n", _git_run.words);
    std::cout.flush();
    if (code != "0")
      frame.log(VP::Level::warn,
                std::format("git {} ended with {}", _git_run.words, code));
    if (rows > git_rows)
      frame.commands().send(std::format("open {}", VP::quoted(path(git_name))));
  }

  bool written(VP::FilePort &files, std::string_view done) const {
    const std::vector<std::string> names = files.list(_kept.string());
    return std::ranges::find(names, done) != names.end();
  }

  std::string path(std::string_view name) const {
    return (_kept / name).string();
  }

  std::string _program;
  std::string _script;
  std::filesystem::path _kept;
  std::string _name;
  VP::Command _diff;
  VP::Command _git;
  Run _diff_run{.out = diff_name, .done = done_name, .within = written_within};
  Run _git_run{.out = git_name, .done = git_done_name, .within = git_within};
};

} // namespace

VP_OPERATOR(Changes);
