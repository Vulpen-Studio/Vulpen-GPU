#include "runtime/Operator.h"
#include "shared/Apart.h"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iostream>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// "Search me, O God, and know my heart: try me, and know my thoughts:" Psalm 139:23

// What a line's script wrote stays in this folder, so the editor holding it rereads it
// at the next.
constexpr std::string_view kept = ".vulpen/changes";
constexpr std::string_view diff_name = "changes.diff";
constexpr std::string_view git_name = "git.txt";
constexpr std::string_view git_ended_name = "git-ended"; // holds how git ended
// How long a diff, and a git line, as a push may take minutes, may take: past what the
// script stops each at, 25 seconds and ten minutes.
constexpr auto written_within = std::chrono::seconds(30);
constexpr auto git_within = std::chrono::seconds(11 * 60);
constexpr std::size_t files_listed =
    40; // in the terminal; the editor shows them all (A03)
constexpr std::size_t git_rows =
    60; // of what git said; the editor shows it all past them

// diff: what changed since the last commit, as git says it, in the terminal and the
// editor; git: any git line, in the repository of the folder the prompt shows, as in a
// shell there, so a person manages the repository from vulpen. git runs apart, one diff
// and one git at a time, as each has one file of what it said. diff names each file from
// where vulpen started, as the terminal counts a path pressed. Neither is kept in the
// session log's edits, as neither changes the graph (V08): a replay never runs git again,
// and undo leaves what git did.
class Changes final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _diff_run.bind(node, kept, diff_name);
    _git_run.bind(node, kept, git_ended_name);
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
    return call.is(_git) ? run_git(call) : run_diff(call);
  }

  // The script's words are where it writes, where vulpen started, the prompt's folder and
  // the files the line names, from there.
  void run_diff(VP::Call &call) {
    if (_diff_run.running())
      throw std::runtime_error(
          "diff still runs; the files it changed list here once it ends");
    std::vector<std::string> words{_diff_run.path(diff_name),
                                   std::filesystem::current_path().string(),
                                   call.resolved(".")};
    for (const std::string_view file : call.arguments())
      words.push_back(call.resolved(file));
    _diff_run.start(call, std::move(words));
    call.reply("started git diff; the files it changed list here once it ends");
  }

  // The script's words are git, where it writes what git said and how it ended, the
  // prompt's folder and the line whole, which the part keeps to name it.
  void run_git(VP::Call &call) {
    if (_git_run.running())
      throw std::runtime_error(std::format(
          "git {} still runs; what it says prints here once it ends", _git_words));
    _git_words = VP::joined(call.arguments(), " ");
    _git_run.start(call,
                   {"git",
                    _git_run.path(git_name),
                    _git_run.path(git_ended_name),
                    call.resolved("."),
                    _git_words});
    call.reply(
        std::format("started git {}; what it says prints here once it ends", _git_words));
  }

  void cook(VP::Cook &frame) override {
    if (const auto text = _diff_run.ended(frame, written_within, "diff"))
      show_diff(frame, *text);
    if (const auto code = _git_run.ended(frame, git_within, "git"))
      show_git(frame, *code);
  }

  // The rows before the first blank one name the files changed, one a row; the editor
  // shows the whole diff.
  void show_diff(VP::Cook &frame, std::string_view text) {
    std::size_t listed = 0;
    for (const std::string_view row : VP::rows_in(text)) {
      if (row.empty() || listed > files_listed)
        break;
      std::cout << (listed++ < files_listed ? row : "and more, in the editor") << '\n';
    }
    std::cout.flush();
    if (text.find('\n') + 1 < text.size())
      frame.commands().send(
          std::format("open {}", VP::quoted(_diff_run.path(diff_name))));
  }

  // What git said, a row each line, the first git_rows of it past them and the whole in
  // the editor; then how it ended: a line past tense, or a warning naming git's code, so
  // a failure stands out (A02).
  void show_git(VP::Cook &frame, std::string_view ended) {
    const std::string text = frame.files().read(_git_run.path(git_name));
    const std::vector<std::string_view> rows = VP::rows_in(text);
    for (const std::string_view row : rows | std::views::take(git_rows))
      std::cout << row << '\n';
    if (rows.size() > git_rows)
      std::cout << std::format("and {} more rows, in the editor\n",
                               rows.size() - git_rows);
    const std::string_view code = ended.substr(0, ended.find_first_of("\r\n"));
    if (code == "0")
      std::cout << std::format("ran git {}\n", _git_words);
    std::cout.flush();
    if (code != "0")
      frame.log(VP::Level::warn, std::format("git {} ended with {}", _git_words, code));
    if (rows.size() > git_rows)
      frame.commands().send(std::format("open {}", VP::quoted(_git_run.path(git_name))));
  }

  VP::Command _diff;
  VP::Command _git;
  Apart _diff_run;
  Apart _git_run;
  std::string _git_words; // the git line it runs, or ran last
};

} // namespace

VP_OPERATOR(Changes);
