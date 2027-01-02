#include "git-status/GitStatus.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <filesystem>
#include <format>
#include <string>
#include <string_view>

// The library's ide/git-status: what git says of the files a remote lacks, as a script
// run apart writes it, here the case in its place, no program started. A reading hands on
// its marks and names what git could not read, once while it stays.

namespace VP::bench {

namespace {

struct Framed {
  Running<GitStatus> node{{{"program", "python3"}, {"script", "script.py"}}};
  FakeInput input;
  FakeCommands commands;
  FakeProcesses processes;

  explicit Framed(const Rows &rows) {
    node.bind.folder_path = planted(rows, {"script.py="}).string();
    node.bind.node_name = "marks";
    node.bind.view_named = "v";
    node.bound();
    node.cook.file_port = &node.files;
    node.cook.input_port = &input;
    node.cook.command_port = &commands;
  }
  // The frame after the script wrote this reading: what the node hands on, sends and
  // logs.
  std::string read(std::string_view reading, Rows &rows) {
    node.files.save(File{0}, reading);
    commands.sent.clear();
    node.cook.said.clear();
    node.cooked();
    std::string text;
    for (const auto &[path, mark] : node.port<VP_VIEW::GitStatus>("status").marked)
      text += std::format(
          "{} {}, ", mark == VP_VIEW::GitMark::changed ? "changed" : "untracked", path);
    return std::format("{}sent {}, logged {}",
                       text,
                       show(commands.sent, rows.names()),
                       show(node.cook.said, rows.names()));
  }
  // git marks, as the node sends it.
  std::string line() {
    FakeCall call;
    call.running = {0};
    call.views = {{"", {}}, {"v", {}}};
    call.file_port = &node.files;
    call.process_port = &processes;
    node.called(call);
    return call.replies.back();
  }
};

} // namespace

void cases(Bench &bench) {
  // What the run before could not read may be over, so the reading it left shows its
  // marks and says no error; the first this run started says it, once while it stays, and
  // again once it was gone.
  bench.check("GitStatus.cpp/GitStatus::take", [](Rows &rows) {
    constexpr std::string_view failed = "changed /r/a.cpp\nerror /r: no git\n";
    Framed frame(rows);
    rows.row("01 left by the run before -> " + frame.read(failed, rows));
    rows.row("02 git marks -> " + frame.line());
    rows.row("03 the same, read anew -> " + frame.read(failed, rows));
    frame.line();
    rows.row("04 and again -> " + frame.read(failed, rows));
    frame.line();
    rows.row("05 no error, a file more -> " +
             frame.read("untracked /r/b.cpp\nchanged /r/a.cpp\n", rows));
    frame.line();
    rows.row("06 the error back -> " + frame.read(failed, rows));
  });
}

} // namespace VP::bench
