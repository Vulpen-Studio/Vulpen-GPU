#include "shared/Apart.h"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

// The library's shared/Apart.h: a script a part runs apart, started by a line and ended
// once the file it writes last is new, in the sandbox, no program started: a case writes
// what the script would.

namespace VP::bench {

namespace {

constexpr std::chrono::hours long_enough{1};

// A node whose params name a script beside it, and the run it holds.
struct Part {
  explicit Part(const Rows &rows, std::string_view view = {})
      : root(planted(rows, {}) / "part") {
    Files::save((root / "script.py").string(), "");
    bind.folder_path = root.string();
    bind.node_name = "changes";
    bind.view_named = view;
    bind.params = {{"program", "python3"}, {"script", "script.py"}};
    run.bind(bind, "out", "last.txt");
    files.node_files = bind.files;
    call.file_port = &files;
    call.process_port = &processes;
    cook.file_port = &files;
  }

  // What a line that runs the script answers: what it started, or why it is refused, the
  // sandbox left out of each path.
  std::string started() {
    try {
      run.start(call, {run.path("last.txt"), "a b"});
      return said(processes.started.back());
    } catch (const std::runtime_error &refused) {
      return said(refused.what());
    }
  }

  // As the script writes the file, which its version tells.
  void write(std::string_view text) {
    files.save(File{0}, text);
  }

  std::string said(std::string text) const {
    std::ranges::replace(text, '\\', '/');
    const std::string top = root.generic_string() + "/";
    for (std::size_t at = text.find(top); at != std::string::npos; at = text.find(top))
      text.erase(at, top.size());
    return text;
  }

  static std::string shown(const std::optional<std::string_view> &text) {
    return text ? escaped(*text) : "nothing";
  }

  std::filesystem::path root;
  FakeBind bind;
  SandboxFiles files;
  FakeProcesses processes;
  FakeCall call;
  FakeCook cook;
  ::Apart run;
};

} // namespace

void cases(Bench &bench) {
  bench.check("Apart.h/Apart::start", [](Rows &rows) {
    Part part(rows);
    rows.row(std::format("running {}", part.run.running().has_value()));
    rows.row(std::format("{}; running {}, its folder there {}",
                         part.started(),
                         part.run.running().has_value(),
                         std::filesystem::is_directory(part.root / "out")));
    part.processes.missing = "python3";
    rows.row("a program not there: " + part.started());
    Files::remove((part.root / "script.py").string());
    rows.row("a script not there: " + part.started());
    Part hosted(rows, "ide");
    hosted.processes.missing = "python3";
    rows.row("in a view of a name: " + hosted.started());
  });

  // A file an earlier run left is none of a run's, nor is one written while none runs.
  bench.check("Apart.h/Apart::ended", [](Rows &rows) {
    Part part(rows);
    const auto ended = [&](std::string_view when, std::chrono::seconds within) {
      const std::string text = part.shown(part.run.ended(part.cook, within, "diff"));
      rows.row(
          std::format("{}: {}, running {}", when, text, part.run.running().has_value()));
    };
    part.write("left by the last vulpen");
    ended("before any run", long_enough);
    part.started();
    ended("started", long_enough);
    part.write("one\n");
    ended("written", long_enough);
    ended("the frame after", long_enough);
    part.started();
    part.write("one\n");
    ended("a run writing the same again", long_enough);
    part.started();
    part.write("");
    ended("a run writing nothing", long_enough);
    part.started();
    ended("past its time", std::chrono::seconds(0));
    for (const std::string &line : part.cook.said)
      rows.row("logged " + part.said(line));
    part.write("late");
    ended("written late", long_enough);
  });

  // A part that reads whatever comes, as git marks: what is there at the first frame, and
  // what one given up still wrote.
  bench.check("Apart.h/Apart::written", [](Rows &rows) {
    Part part(rows);
    const auto written = [&](std::string_view when) {
      rows.row(std::format("{}: {}", when, part.shown(part.run.written(part.cook))));
    };
    part.write("left by the last vulpen");
    written("the first frame");
    written("the second");
    part.started();
    rows.row(std::format(
        "given up: {}, again: {}", part.run.stop_waiting(), part.run.stop_waiting()));
    part.write("late");
    written("written late");
  });
}

} // namespace VP::bench
