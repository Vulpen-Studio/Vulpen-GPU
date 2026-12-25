#include "agent/Agent.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// The library's parts/agent, in a sandbox that holds its conversations, where no claude
// is asked: what comes of a conversation whose job still runs, by the files the bridge
// and its runner write. A slip there asks a person's question in another conversation
// (F-406), or drops it.

namespace VP::bench {

namespace {

// A run of the part, and the next in the same folder, as quit restart starts one. A
// line's answer or its refusal, or what a look at the mailbox sent, and said in #1.
struct Talk {
  std::filesystem::path place;
  std::unique_ptr<Running<Agent>> node;
  FakeCommands commands;
  SandboxFiles files;
  FakeProcesses processes;
  std::size_t logged = 0; // bytes of conversation #1's log looked at so far

  explicit Talk(const Rows &rows) : place(planted(rows, {"bridge.py="})) {
    commands.listed.emplace();
    commands.logged.emplace();
    commands.now = "";
    start(0);
  }

  void start(std::uint64_t frame) {
    if (node)
      dynamic_cast<Operator &>(node->handler()).end(files);
    node = std::make_unique<Running<Agent>>(
        std::vector<std::pair<std::string, std::string>>{{"program", "python3"},
                                                         {"bridge", "bridge.py"},
                                                         {"mode", "auto"},
                                                         {"effort", "default"},
                                                         {"model", "default"},
                                                         {"tools", "lean"}});
    node->bind.folder_path = place.string();
    node->bound();
    node->cook.frame = frame;
    node->cook.command_port = &commands;
    node->cook.file_port = &files;
  }

  std::string typed(std::vector<std::string> words, Rows &rows) {
    FakeCall call; // ai itself, the first command bind registers
    call.words = std::move(words);
    call.command_port = &commands;
    call.file_port = &files;
    call.process_port = &processes;
    try {
      node->called(call);
      return "answered " + show(call.replies, rows.names());
    } catch (...) {
      return thrown();
    }
  }

  // What claude's side hands the run, a file in its mailbox, the one folder there beside
  // the jobs'.
  void hand(std::string_view name, std::string_view text) {
    for (const std::string &each : files.list(held("").string()))
      if (each.ends_with('/') && each != std::format("{}/", jobs_folder))
        Files::save(held(each) / to_vulpen / name, text);
  }

  // A file beside the mailboxes, as a conversation's and a job's are.
  std::filesystem::path held(std::string_view name) const {
    return place / mailboxes / name;
  }

  // A look at the mailbox, and what it sent.
  std::string heard(Rows &rows) {
    std::this_thread::sleep_for(look_every);
    commands.sent.clear();
    node->cooked();
    rows.skip(); // what it printed, which the conversation's log holds too
    return show(commands.sent, rows.names());
  }

  std::string looked(Rows &rows) {
    const std::string sent = heard(rows);
    const std::string log = files.read(held("1.log").string());
    const std::string said = log.substr(std::min(logged, log.size()));
    logged = log.size();
    return std::format("sent {}, said {}", sent, show(said, rows.names()));
  }
};

} // namespace

void cases(Bench &bench) {
  // A conversation whose job runs stays, whether named alone or in a range, as the next
  // new one would take its number and the job's end ask there; it goes once the job
  // ended.
  bench.check("Agent.cpp/Agent::remove, a job of its runs", [](Rows &rows) {
    Talk talk(rows);
    for (int each = 0; each < 3; ++each)
      talk.typed({"/new"}, rows);
    const std::string now = std::to_string(seconds_now());
    Files::save(talk.held("jobs/1.job"), "chat 3\nsince " + now + "\ncommand\nsleep 9\n");
    Files::save(talk.held("jobs/1.beat"), now);
    rows.row("/remove 3 -> " + talk.typed({"/remove", "3"}, rows));
    rows.row("/remove 1-3 -> " + talk.typed({"/remove", "1-3"}, rows));
    rows.row("/remove 2 -> " + talk.typed({"/remove", "2"}, rows));
    Files::save(talk.held("jobs/1.end"), "how succeeded\nended " + now + "\nran 9\n");
    rows.row("the job ended, /remove 3 -> " + talk.typed({"/remove", "3"}, rows));
  });

  // What a job was to ask is asked as its conversation's next turn; in one that goes on
  // remotely it waits, with what another job was to ask, through a new run too, until ai
  // /back brought the conversation here. A /remote that came to nothing leaves it asked.
  bench.check("Agent.cpp/Agent::job_ended, its conversation remote", [](Rows &rows) {
    Talk talk(rows);
    talk.typed({"/new"}, rows);
    talk.hand("1.job", "1\njob 1 succeeded\nsay what it did");
    rows.row("here -> " + talk.looked(rows));
    Files::save(talk.held("1.remote"), "name vulpen #1\nlink https://claude.ai/code/s\n");
    talk.hand("2.job", "1\njob 2 succeeded\nland it");
    rows.row("remote -> " + talk.looked(rows));
    talk.hand("3.job", "1\njob 3 failed\nsay why");
    rows.row("remote, another -> " + talk.looked(rows));
    talk.start(1);
    talk.looked(rows);
    rows.row("a new run, /back -> " + talk.typed({"/back"}, rows));
    talk.hand("4.job", "1\njob 4 succeeded\nand the last");
    rows.row("coming back -> " + talk.looked(rows));
    Files::remove(talk.held("1.remote"));
    talk.hand("5.end", "aside-back-1\n");
    rows.row("back -> " + talk.looked(rows));
    talk.hand("6.end", "aside-back-1\n");
    rows.row("asked once -> " + talk.looked(rows));
  });

  // Claude's undo of a step that set this node, as the person's ai /mode, is made again
  // and refused; one of any other step runs, and undo through type, which runs later,
  // does not.
  bench.check("Agent.cpp/Agent::run, undo of a setting of its own", [](Rows &rows) {
    Talk talk(rows);
    talk.typed({"/new"}, rows);
    View view;
    view.name = talk.node->bind.view_named;
    for (const std::string &name : {talk.node->bind.node_name, std::string("draw")}) {
      view.nodes.emplace_back().name = name;
      view.nodes.back().params = {{"mode", "plan"}};
    }
    talk.node->cook.views.emplace(view.name, view);
    std::size_t set = 0; // the node the last step set, by its place in the view
    talk.commands.answers = [&](std::string_view line) -> std::string {
      const bool undone = line.find("undo") != std::string_view::npos;
      if (undone || line.find("redo") != std::string_view::npos)
        talk.node->cook.views.begin()->second.nodes[set].params.front().value =
            undone ? "auto" : "plan";
      return std::format("ran {}", line);
    };
    std::size_t stem = 0;
    for (const auto &[line, at] : std::vector<std::pair<std::string, std::size_t>>{
             {"undo", 0}, {"cli: undo", 0}, {"undo", 1}, {"type cli: undo", 0}}) {
      set = at;
      talk.hand(std::format("{}.run", ++stem), std::format("\n{}\n", line));
      const std::string sent = talk.heard(rows);
      std::string answer;
      for (const std::string &each : talk.files.list(talk.held("").string()))
        if (each.ends_with('/') && each != std::format("{}/", jobs_folder))
          answer = talk.files.read(
              (talk.held(each) / to_agent / std::format("{}.ran", stem)).string());
      rows.row(std::format("{}, the step set {} -> sent {}; {}",
                           line,
                           at == 0 ? "this node" : "another",
                           sent,
                           escaped(answer)));
    }
  });
}

} // namespace VP::bench
