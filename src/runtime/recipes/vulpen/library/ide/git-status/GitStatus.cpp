#include "contracts/GitStatus.h"
#include "runtime/Operator.h"
#include "runtime/View.h"
#include "shared/Apart.h"
#include "shared/Poll.h"
#include "shared/Presented.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

// "For there is nothing hid, which shall not be manifested; neither was any thing kept
// secret, but that it should come abroad." Mark 4:22

// The folder a reading is written in, by the node's name.
constexpr std::string_view kept_folder = ".vulpen/git-status";
// Beside it, by the node's name and this ending, the files open in an editor, which the
// script reads.
constexpr std::string_view opened_ending = ".open";
// The port its status goes by, to an editor whose files param names the files it holds.
constexpr std::string_view status_port = "status";
constexpr std::string_view files_param = "files";
// A reading not written this long after is named in the log, as the script's own errors
// go nowhere a person reads (A02); it is still taken if it comes, as git on a machine
// busy compiling may take longer. Twice that long after, it is given up, so a reading
// that never comes, as a script that ended with nothing written, stops no mark for long:
// the next starts as after one that ended. The script stops each git it runs past a
// minute, so the readings left running stay few (A03).
constexpr auto written_within = std::chrono::seconds(30);
constexpr auto given_up_after = 2 * written_within;
// Not git status, which the changes part's git runs as typed, git printing it.
constexpr std::string_view marks_line = "git marks";
// What a row of a reading starts with, as the script writes them.
constexpr std::string_view changed_word = "changed";
constexpr std::string_view untracked_word = "untracked";
constexpr std::string_view error_word = "error";
constexpr std::string_view committed_word = "committed";
// In a row of an open file, for the blob where the part holds none, and for the size
// where the script hands no text, as the part holds that blob.
constexpr std::string_view none_word = "-";

// git marks: what git says of the files a remote lacks, in the repositories holding the
// views vulpen hosts, for the parts that mark them, and what the last commit holds of
// each file open in an editor it hands this to, which marks its rows by it. git runs
// apart, as diff runs it. The part sends git marks itself, two seconds after a reading
// ends while a person is there, and half a minute after one with nobody there, as Poll
// says; a reading that cannot start is named in the log once and stops them, until the
// line comes again or the part binds anew, and one late is named once, until a reading
// comes, and waited for a while, the line starting another meanwhile.
class GitStatus final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _name = node.name();
    _view = node.view_name();
    _run.bind(node, kept_folder, _name);
    _status = &node.output<VP_VIEW::GitStatus>(status_port);
    _read = node.command(
        marks_line,
        "reads git anew, apart, for the files a remote lacks in the repositories holding "
        "the views vulpen hosts: changed, as edited, staged or committed since a remote "
        "took them, or untracked; and what the last commit holds of the files open in an "
        "editor, which marks the rows that differ; it reads every two seconds alone, and "
        "every 30 once no input came for a minute");
    _stopped = false;
  }

  void command(VP::Call &call) override {
    if (_run.running() && !_late) {
      call.reply("git reads already; what it says shows once it ends");
      return;
    }
    std::vector<std::string> folders;
    hosted(call, "", folders);
    const std::size_t views = folders.size();
    const std::string open = _run.path(_name + std::string(opened_ending));
    folders.insert(folders.begin(), {_run.path(_name), open});
    // Written again too once it is gone, as where a clean took the folder under the run:
    // the script would find none, and say so at every reading until an editor's files
    // changed, its marks gone meanwhile.
    std::error_code none;
    if (std::string rows = opened(*call.view(_view));
        !_opened || *_opened != rows || !std::filesystem::is_regular_file(open, none)) {
      call.files().save(open, rows);
      _opened = std::move(rows);
    }
    // One that cannot start stops the readings, so the log names it once rather than at
    // every reading (A02).
    _stopped = true;
    _run.start(call, std::move(folders));
    _stopped = false;
    _started = true;
    const auto marked = [&](VP_VIEW::GitMark mark) {
      return std::ranges::count(_status->marked, mark, &Marked::value_type::second);
    };
    call.reply(std::format("started git on the repositories holding {} views; the last "
                           "reading found {} files and folders changed, {} untracked",
                           views,
                           marked(VP_VIEW::GitMark::changed),
                           marked(VP_VIEW::GitMark::untracked)));
  }

  // What a reading wrote, once its file changes, and the next once one is due after it,
  // so one reads at a time. By the wall's clock, not the frame's: git takes the time it
  // takes, and a run faster than its rate would start it as often as frames go by.
  void cook(VP::Cook &frame) override {
    const double seconds =
        std::chrono::duration<double>(Apart::Clock::now().time_since_epoch()).count();
    _poll.hear(frame.input(), seconds);
    if (const auto text = _run.written(frame)) {
      take(frame, *text);
      if (_run.stop_waiting())
        _poll.read(seconds);
      if (std::exchange(_late, false))
        frame.log(
            VP::Level::info,
            std::format("{}: the late reading came, so the marks go on", marks_line));
    }
    if (const auto running = _run.running(); running >= given_up_after) {
      _run.stop_waiting();
      _poll.read(seconds);
    } else if (running >= written_within && !std::exchange(_late, true))
      frame.log(VP::Level::error,
                std::format("{}; its reading is taken if it comes, and given up in {} s, "
                            "for another; run it by hand to see why",
                            _run.wrote_nothing(marks_line, written_within),
                            (given_up_after - written_within).count()));
    if (!_run.running() && !_stopped && _poll.due(seconds))
      frame.commands().send(std::format("{}: {}", _view, marks_line));
  }

  using Marked = std::vector<std::pair<std::string, VP_VIEW::GitMark>>;

  // The files open in the editors its status goes to, a row each: the blob it holds of
  // the file, so the script hands on no text it has, and the file's path.
  std::string opened(const VP::View &own) const {
    std::string rows;
    for (const VP::Connection &connection : own.connections)
      if (connection.from.node == _name && connection.from.port == status_port)
        for (const VP::Endpoint &to : connection.to)
          for (const std::string &path :
               split_names(VP::unquoted(held_param(own, to.node, files_param)))) {
            const VP_VIEW::Committed *const held = _status->commit_of(path);
            rows.append(held ? std::string_view(held->blob) : none_word)
                .append(" ")
                .append(path)
                .append("\n");
          }
    return rows;
  }

  // Takes a row's first word off it, and the blank after it.
  static std::string_view word_off(std::string_view &row) {
    const std::string_view word = row.substr(0, row.find(' '));
    row.remove_prefix(std::min(word.size() + 1, row.size()));
    return word;
  }

  // A row a file or a folder a remote lacks, as `changed PATH` or `untracked PATH`, or
  // `error TEXT` for a repository git could not read, which the log names as it changes;
  // handed on, sorted, only as it differs, so the parts marking it mark anew only then.
  // And `committed BLOB SIZE PATH` for a file open in an editor, that many bytes of text
  // and a break after it, or none where it holds that blob; one no row names goes.
  void take(VP::Cook &frame, std::string_view text) {
    Marked marked;
    std::vector<VP_VIEW::Committed> committed;
    std::string errors;
    while (!text.empty()) {
      std::string_view rest = text.substr(0, text.find('\n'));
      text.remove_prefix(std::min(rest.size() + 1, text.size()));
      const std::string_view word = word_off(rest);
      if (word == changed_word || word == untracked_word)
        marked.emplace_back(rest,
                            word == changed_word ? VP_VIEW::GitMark::changed
                                                 : VP_VIEW::GitMark::untracked);
      else if (word == committed_word)
        take_committed(rest, text, committed);
      else if (word == error_word)
        errors.append(errors.empty() ? "" : "; ").append(rest);
    }
    _status->committed = std::move(committed);
    std::ranges::sort(marked);
    if (marked != _status->marked) {
      _status->marked = std::move(marked);
      ++_status->changes;
    }
    // One a run before left shows its marks, but what it could not read may be over: the
    // first this run started says it.
    if (_started && std::exchange(_errors, errors) != errors && !errors.empty())
      frame.log(VP::Level::error, std::format("{}: {}", marks_line, errors));
  }

  // An open file's row past its first word, and its text after it, taken off what is
  // left.
  void take_committed(std::string_view row,
                      std::string_view &text,
                      std::vector<VP_VIEW::Committed> &committed) const {
    const std::string_view blob = word_off(row);
    const std::string_view sized = word_off(row);
    if (sized == none_word) {
      if (const VP_VIEW::Committed *const held = _status->commit_of(row))
        committed.push_back(*held);
      return;
    }
    std::size_t size = 0;
    std::from_chars(sized.data(), sized.data() + sized.size(), size);
    committed.push_back({.path = std::string(row),
                         .blob = std::string(blob),
                         .text = std::string(text.substr(0, size))});
    text.remove_prefix(std::min(size + 1, text.size()));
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

  Apart _run;
  std::string _name;
  std::string _view; // the one it runs in, where its own lines go
  // The rows of the open files as last written for the script, written anew only as they
  // differ or the file is gone; none before the first.
  std::optional<std::string> _opened;
  VP_VIEW::GitStatus *_status = nullptr;
  VP::Command _read;
  // The errors the last reading named; whether this node started one yet; whether one was
  // late since a reading last came; when the next is due; whether the readings stopped.
  std::string _errors;
  bool _started = false;
  bool _late = false;
  Poll _poll;
  bool _stopped = false;
};

} // namespace

VP_OPERATOR(GitStatus);
