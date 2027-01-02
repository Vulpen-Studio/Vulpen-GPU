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
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// The library's ide/agent, in a sandbox that holds its conversations, where no claude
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
  std::size_t logged = 0;           // bytes of conversation #1's log looked at so far
  std::vector<std::string> replied; // what the line typed last answered, whole

  // The views hosted: the start view, and the project life while a case has it open.
  std::map<std::string, View, std::less<>> views;

  // The project life opened, its manifest in the sandbox, or closed.
  void life(bool open) {
    const std::filesystem::path file = place / "projects/life/view.vlp";
    views.clear();
    views[""] = {.name = "cli", .file = place / "apps/cli/view.vlp"};
    if (open) {
      views[""].children = {{.name = "life", .file = file}};
      views["life"] = {.name = "life", .file = file};
    }
    node->cook.views = views;
  }

  explicit Talk(const Rows &rows)
      : place(planted(rows, {"bridge.py=", "projects/life/view.vlp="})) {
    commands.listed.emplace();
    commands.logged.emplace();
    commands.now = "";
    start(0);
    life(false);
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
    node->cook.views = views;
  }

  // at: the view the line is typed in, by its name.
  std::string
  typed(std::vector<std::string> words, Rows &rows, std::string_view at = {}) {
    FakeCall call; // ai itself, the first command bind registers
    call.words = std::move(words);
    call.views = views;
    call.addresses = at;
    call.command_port = &commands;
    call.file_port = &files;
    call.process_port = &processes;
    try {
      node->called(call);
      replied = call.replies;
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

  // The mailboxes, each by what it holds for claude's side, in that order, as their own
  // names are random.
  std::string box(Rows &rows) {
    std::vector<std::string> boxes;
    for (const std::string &each : files.list(held("").string()))
      if (each.ends_with('/') && each != std::format("{}/", jobs_folder))
        boxes.push_back(show(files.list((held(each) / to_agent).string()), rows.names()));
    std::ranges::sort(boxes);
    return std::format("{} mailbox{}: {}",
                       boxes.size(),
                       boxes.size() == 1 ? "" : "es",
                       joined(boxes, " and "));
  }

  // What claude's side takes from the mailbox, where it is there.
  void take(std::string_view name) {
    for (const std::string &each : files.list(held("").string()))
      if (each.ends_with('/') && std::filesystem::exists(held(each) / to_agent / name))
        Files::remove(held(each) / to_agent / name);
  }

  // What conversation #1's log holds so far is not looked at.
  void unlogged() {
    logged = files.read(held("1.log").string()).size();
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
  // Which run holds the conversations, by the mailbox named beside them: the run that
  // asks takes them where no other beats, or where the one that does started before it
  // with its view, which it now runs alone. The clocks are given, but the steady one,
  // which moves less here than a beat may stand still.
  bench.check("Mailbox.h/Holder::other", [](Rows &rows) {
    static constexpr std::int64_t now = 1000;
    const auto asked = [&](std::string_view what,
                           const std::vector<std::string> &tree,
                           const LoneRun &alone = {}) {
      const std::filesystem::path all = planted(rows, tree);
      SandboxFiles files;
      Holder holder;
      const std::optional<std::int64_t> other =
          holder.other(files, all / "mine", now, alone);
      rows.row(
          std::format("{} -> {}; holder {}",
                      what,
                      other ? std::format("another run's, since {}", *other) : "its own",
                      Files::text(all / "holder")));
    };
    const std::string beats =
        "theirs/.about=folder x\nsince 100\nbeat 990\nprocess 7\nview v\n";
    asked("nobody holds them", {});
    asked("this run does", {"holder=mine"});
    asked("a run that beats", {"holder=theirs", beats});
    asked("a run whose beat stopped",
          {"holder=theirs", "theirs/.about=since 100\nbeat 900\n"});
    asked("a run whose mailbox is gone", {"holder=theirs"});
    asked("one of this run's view, from before it",
          {"holder=theirs", beats},
          {.started = "v", .since = 200});
    asked("one of this run's view, from after it",
          {"holder=theirs", beats},
          {.started = "v", .since = 50});
    asked(
        "one of another view", {"holder=theirs", beats}, {.started = "w", .since = 200});
    asked("one that names no view",
          {"holder=theirs", "theirs/.about=since 100\nbeat 990\n"},
          {.started = "v", .since = 200});
  });
  // The mailboxes whose beat stopped go, folders in them too; one still being made, one
  // that beats, this run's own and the files beside them stay.
  bench.check("Mailbox.h/clear_silent", [](Rows &rows) {
    const std::filesystem::path all = planted(rows,
                                              {"1.log=said",
                                               "beats/.about=beat 9990\n",
                                               "made/in=x",
                                               "mine/.about=beat 1\n",
                                               "silent/.about=beat 1\n",
                                               "silent/in/deep=x"});
    SandboxFiles files;
    clear_silent(files, all / "mine", 10000);
    rows.row("left: " + tree_of(all));
  });
  // What a run left with turns in flight, taken once: its turns go as they are taken.
  bench.check("Mailbox.h/Holder::take_left", [](Rows &rows) {
    const auto taken = [&](std::string_view what, const std::vector<std::string> &tree) {
      const std::filesystem::path all = planted(rows, tree);
      SandboxFiles files;
      for (const std::string_view time : {"", ", again"}) {
        const std::optional<Holder::Left> left = Holder::take_left(files, all);
        rows.row(std::format("{}{} -> {}; there {}",
                             what,
                             time,
                             left ? std::format("{} at {}, turns {}",
                                                left->mailbox.filename().string(),
                                                left->at,
                                                show(left->turns, rows.names()))
                                  : "none",
                             tree_of(all)));
      }
    };
    taken("no run held them", {});
    taken("one that still beats", {"holder=theirs", "theirs/.about=beat 990\n"});
    taken("one that left turns",
          {"holder=theirs",
           "theirs/.about=beat 990\nleft 995\n",
           "theirs/.turns=chat 1\n"});
    taken("one whose turns another took",
          {"holder=theirs", "theirs/.about=beat 990\nleft 995\n"});
  });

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

  // The files a conversation changed, as the bridge counted them: most lines first, those
  // past what a menu holds left to the file, a row a file where no menu is; one file of
  // them; and none counted, or every turn taken back.
  bench.check("Agent.cpp/Agent::list_changes", [](Rows &rows) {
    Talk talk(rows);
    talk.typed({"/new"}, rows);
    static constexpr std::string_view standing = " standing ";
    const auto asked = [&](std::string_view when, std::vector<std::string> words) {
      talk.commands.sent.clear();
      const std::size_t before = talk.processes.started.size();
      const std::string what = joined(words, " ");
      std::string answer = talk.typed(std::move(words), rows);
      if (const std::size_t clock = answer.find(" at "); clock != std::string::npos)
        answer.replace(clock, sizeof(" at 00:00:00") - 1, " at <time>");
      rows.row(std::format("{}: ai {} -> {}, sent {}",
                           when,
                           what,
                           answer,
                           show(talk.commands.sent, rows.names())));
      // Without the mailbox, the word after, which a run names anew.
      for (std::size_t at = before; at < talk.processes.started.size(); ++at)
        if (const std::string &line = talk.processes.started[at];
            line.find(standing) != std::string::npos)
          rows.row(
              "  starts standing <mailbox>" +
              show(line.substr(line.find(' ', line.find(standing) + standing.size())),
                   rows.names()));
    };
    asked("never counted", {"/diff", "all"});
    const std::string file = (talk.place / "bridge.py").string();
    Files::save(
        talk.held("1.changes"),
        std::format("1\t0\t/gone/a b.txt\n12\t300\t{}\nno row\n0\t0\t/bytes\n", file));
    asked("counted", {"/diff", "all"});
    asked("counted", {"/diff", file});
    asked("counted", {"/diff", "/gone/a b.txt"});
    asked("counted", {"/diff", "/never"});
    asked("without the mark", {"diff", "all"});
    Files::save(talk.held("1.changes"),
                std::format("committed\t2\t/gone/a b.txt\ncommitted\t1\t{}\n"
                            "3\t1\t{}\n",
                            file,
                            file));
    asked("some committed", {"/diff", "all"});
    asked("some committed", {"/diff", file});
    Files::save(talk.held("1.changes"), std::format("committed\t2\t{}\n", file));
    asked("all committed", {"/diff", "all"});
    asked("all committed", {"/diff", file});
    asked("counted anew", {"/diff", "count"});
    Files::save(talk.held("1.changes"),
                std::format("1\t0\t/gone/a b.txt\n12\t300\t{}\n0\t0\t/bytes\n", file));
    talk.commands.listed->push_back("menu [<value>...]");
    asked("in a window", {"/diff", "all"});
    std::string many;
    for (std::size_t each = 0; each < changed_most + 2; ++each)
      many += std::format("{}\t0\t/{}\n", each, each);
    Files::save(talk.held("1.changes"), many);
    asked("in a window, more than it holds", {"/diff", "all"});
    Files::save(talk.held("1.changes"), "");
    asked("every turn taken back", {"/diff", "all"});
  });

  // Git's log of commits grown since the bridge counted has the part ask for a count, a
  // log as it was does not; the bridge's word that it counted shows each conversation's.
  bench.check("Agent.cpp/Agent::look, a commit since the count", [](Rows &rows) {
    for (const std::string_view logged : {"as it was", "one commit more"}) {
      Talk talk(rows);
      talk.typed({"/new"}, rows);
      const std::filesystem::path log = talk.place / "HEAD";
      Files::save(log, logged);
      Files::save(
          talk.held("commits"),
          std::format("{}\t{}\n", std::string_view("as it was").size(), log.string()));
      Files::save(talk.held("1.changes"), "3\t1\t/a\ncommitted\t1\t/b\n");
      talk.commands.listed->push_back("type changed <value>...");
      rows.row(std::format("{} -> {}", logged, talk.heard(rows)));
      talk.hand("1.counted", "");
      rows.row("  counted -> " + talk.heard(rows));
    }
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

  // A conversation stays in the desk it began in, through a run of its own too: its line
  // typed in another desk is refused with the one that goes there, view load once its
  // project closed; its next line is begun in its own desk alone; and one whose project
  // is gone goes on where it is opened.
  bench.check("Agent.cpp/Agent::go_to, desks", [](Rows &rows) {
    Talk talk(rows);
    talk.commands.listed = {"type begin [<value>...]"};
    talk.life(true);
    std::size_t step = 0;
    const auto at = [&](std::vector<std::string> words, std::string_view view) {
      talk.commands.sent.clear();
      const std::string answer = talk.typed(words, rows, view);
      rows.row(std::format("{:02} {}, ai {} -> {}; sent {}",
                           ++step,
                           view.empty() ? "the start view" : view,
                           joined(words, " "),
                           words.size() == 1 && words[0].starts_with(conversation_mark) &&
                                   answer.starts_with("answered")
                               ? std::string("answered")
                               : answer,
                           show(talk.commands.sent, rows.names())));
    };
    at({"/new"}, "");
    at({"/new"}, "life");
    for (const bool again : {false, true}) {
      if (again) {
        talk.start(0);
        rows.row(std::format("{:02} a new run", ++step));
      }
      at({"#1"}, "life");
      at({"#2"}, "");
      at({"#1"}, "");
      at({"#2"}, "life");
    }
    talk.life(false);
    rows.row(std::format("{:02} life closed", ++step));
    at({"#2"}, "");
    talk.start(0);
    rows.row(std::format("{:02} a new run", ++step));
    at({"#2"}, "");
    Files::remove(talk.place / "projects/life/view.vlp");
    rows.row(std::format("{:02} life's folder gone", ++step));
    at({"#2"}, "");
    talk.life(true);
    rows.row(std::format("{:02} a life hosted again", ++step));
    at({"#2"}, "life");
  });

  // ai # lists the conversations the desk opens and nothing else: its own, and one whose
  // project is gone, but none of another desk or of a closed project.
  bench.check("Agent.cpp/Agent::list", [](Rows &rows) {
    Talk talk(rows);
    talk.life(true);
    rows.row("none yet -> " + talk.typed({"#"}, rows));
    talk.typed({"/new"}, rows);
    talk.typed({"/new"}, rows, "life");
    talk.typed({"/new"}, rows);
    talk.typed({"/name", "docking"}, rows);
    rows.row("the start view -> " + talk.typed({"#"}, rows));
    rows.row("life -> " + talk.typed({"#"}, rows, "life"));
    talk.life(false);
    rows.row("the start view, life closed -> " + talk.typed({"#"}, rows));
    Files::remove(talk.place / "projects/life/view.vlp");
    rows.row("the start view, life gone -> " + talk.typed({"#"}, rows));
  });

  // ai alone lists the conversations by their desks: this one's first, then each other's
  // under the line that goes there, a closed project's too, the newest three a row each.
  bench.check("Agent.cpp/Agent::by_desk", [](Rows &rows) {
    Talk talk(rows);
    talk.life(true);
    std::size_t step = 0;
    const auto listed = [&](std::string_view what, std::string_view view) {
      talk.typed({}, rows, view);
      std::vector<std::string> &card = talk.replied; // from the row after the settings
      card.erase(card.begin(), std::ranges::find_if(card, [](const std::string &row) {
                                 return row.starts_with("tools ");
                               }) + 1);
      rows.row(std::format("{} {} -> {}", ++step, what, joined(card, " / ")));
    };
    listed("none yet", "");
    for (int each = 0; each < 5; ++each)
      talk.typed({"/new"}, rows, "life");
    listed("the start view, none its own", "");
    talk.typed({"/new"}, rows);
    listed("the start view", "");
    listed("life", "life");
    talk.life(false);
    listed("the start view, life closed", "");
    Files::remove(talk.place / "projects/life/view.vlp");
    listed("the start view, life gone", "");
  });

  // ai #<n> /here brings a conversation of another desk into this one with its tab, for
  // good, a closed project's too; not while claude answers in it. Its log prints again
  // where its desk closed, as its tab brings no rows then.
  bench.check("Agent.cpp/Agent::bring_here", [](Rows &rows) {
    for (const bool closed : {false, true}) {
      Talk talk(rows);
      talk.commands.listed = {"type begin [<value>...]"};
      talk.life(true);
      talk.typed({"/new"}, rows, "life");
      Files::save(talk.held("1.log"), "> ai so\nan answer\n");
      talk.start(0);
      std::size_t step = 0;
      const auto at = [&](std::vector<std::string> words, std::string_view view) {
        std::this_thread::sleep_for(look_every);
        talk.commands.sent.clear();
        const std::string answer = talk.typed(words, rows, view);
        const std::string sent = show(talk.commands.sent, rows.names());
        talk.node->cooked(); // which prints the log of one whose tab brings none
        rows.row(std::format("life {} {:02} {}, ai {} -> {}; sent {}",
                             closed ? "closed" : "open",
                             ++step,
                             view.empty() ? "the start view" : view,
                             joined(words, " "),
                             words.size() == 1 && answer.starts_with("answered")
                                 ? std::string("answered")
                                 : answer,
                             sent));
      };
      at({"#1"}, "life");
      if (closed)
        talk.life(false);
      at({"#1"}, "");
      at({"#1", "/here"}, "");
      at({"#1", "/here"}, "");
      at({"#1"}, "");
      if (closed)
        talk.life(true);
      at({"#1"}, "life");
      at({"#1", "here"}, "life");
      talk.typed({"so"}, rows, "life");
      rows.skip(); // the clock in its receipt
      at({"#1", "/here"}, "");
      at({"#9", "/here"}, "");
      at({"/here"}, "");
      // One never asked in, there and back, shows what it is for where no tab brought it.
      at({"/new"}, "");
      at({"#2", "/here"}, "life");
      if (closed)
        talk.life(false);
      at({"#2", "/here"}, "");
    }
  });

  // What a job was to ask in a conversation whose project closed meanwhile waits, saying
  // so, and is asked in its desk once that is open and goes on in it.
  bench.check("Agent.cpp/Agent::ask_as_typed, its project closed", [](Rows &rows) {
    Talk talk(rows);
    talk.life(true);
    talk.typed({"/new"}, rows, "life");
    talk.hand("1.job", "1\njob 1 succeeded\nsay what it did");
    rows.row("open, the start view current -> " + talk.looked(rows));
    talk.life(false);
    talk.hand("2.job", "1\njob 2 succeeded\nland it");
    std::this_thread::sleep_for(look_every);
    talk.commands.sent.clear();
    talk.node->cooked(); // whose row in no conversation prints before this one
    rows.row("closed -> sent " + show(talk.commands.sent, rows.names()));
    talk.life(true);
    talk.typed({"#1"}, rows, "life");
    rows.row("open again, ai #1 there -> " + talk.looked(rows));
    rows.row("asked once -> " + talk.looked(rows));
  });

  // An answer goes on into the next run, as through quit restart: that run takes the
  // mailbox over, the turn's log shows again, its bridge is asked whether it still works
  // for the turn, and till it says so no dots show and its line waits. A question waits
  // on through the restart too, a new turn takes a number of its own, and with none in
  // flight the next run makes a mailbox of its own.
  bench.check("Agent.cpp/Agent::take_up", [](Rows &rows) {
    Talk talk(rows);
    talk.commands.listed = {
        "type begin [<value>...]", "type wait [<value>...]", "type asks [<value>...]"};
    talk.commands.answers = [](std::string_view line) {
      return std::format("ran {}", line);
    };
    std::size_t step = 0;
    const auto row = [&](std::string_view what, std::string came) {
      const std::string_view after = " after ";
      if (const std::size_t at = came.find(after); at != std::string::npos)
        came.replace(at + after.size(), came.find(" s:", at) - at - after.size(), "<n>");
      rows.row(std::format("{:02} {} -> {}; {}", ++step, what, came, talk.box(rows)));
    };
    talk.typed({"/new"}, rows);
    talk.typed({"fix", "it"}, rows);
    talk.hand("1.session", "turn-1\none");
    talk.hand("2.say", "turn-1\n\u00b7 reads a.txt\n");
    talk.heard(rows);
    talk.unlogged(); // the clock in its receipt
    talk.start(1);
    row("a new run", talk.looked(rows));
    talk.hand("3.say", "turn-1\n\u00b7 runs ls\n\u2502 a.txt\n\u00b7 reads b.txt\n");
    talk.hand("4.run", "turn-1\ninfo\n");
    row("steps and a line meanwhile", talk.looked(rows));
    talk.take("turn-1.again");
    talk.hand("5.back", "turn-1\n1\none");
    row("its bridge answers", talk.looked(rows));
    row("the line", talk.looked(rows));
    talk.hand("6.ask", "turn-1\nrun `ls`\n    ls");
    row("a question", talk.looked(rows));
    talk.start(2);
    row("a new run", talk.looked(rows));
    talk.take("turn-1.again");
    talk.hand("7.back", "turn-1\n1\none");
    row("its bridge answers", talk.looked(rows));
    talk.typed({"/yes"}, rows);
    row("/yes", talk.looked(rows));
    talk.hand("8.end", "turn-1\n");
    row("its end", talk.looked(rows));
    talk.typed({"and", "this"}, rows);
    talk.start(3);
    talk.unlogged(); // the clock in its receipt
    row("a turn more, a new run", talk.looked(rows));
    talk.take("turn-2.again");
    talk.hand("9.back", "turn-2\n1\ntwo");
    row("another session's bridge", talk.looked(rows));
    talk.take("turn-2.stop");
    talk.start(4);
    row("a new run, none in flight", talk.looked(rows));
  });

  // The next run, as quit restart starts one, shows the log of the conversation its desk
  // went on in, and begins the next line there while a terminal holds its tab; one whose
  // tab the person let go gets none back.
  bench.check("Agent.cpp/Agent::resume, its tab", [](Rows &rows) {
    const auto resumed = [&](std::string_view what, std::vector<Param> params) {
      Talk talk(rows);
      talk.commands.listed = {"type begin [<value>...]"};
      talk.views[""].children = {{.name = "ide", .file = talk.place / "ide/view.vlp"}};
      Node terminal;
      terminal.name = "desks.cli.terminal";
      terminal.params = std::move(params);
      talk.views["ide"] = {.name = "ide", .nodes = {terminal}};
      talk.typed({"/new"}, rows);
      talk.start(1);
      rows.row(std::format("{} -> sent {}", what, talk.heard(rows)));
    };
    resumed("its tab in the terminal", {{"command-line.chats", "1"}});
    resumed("its tab after another's", {{"command-line.chats", "12,1"}});
    resumed("another's tab alone", {{"command-line.chats", "12"}});
    resumed("a terminal with no conversation's tab", {});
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
    talk.node->cook.views[view.name] = view;
    std::size_t set = 0; // the node the last step set, by its place in the view
    talk.commands.answers = [&](std::string_view line) -> std::string {
      const bool undone = line.find("undo") != std::string_view::npos;
      if (undone || line.find("redo") != std::string_view::npos)
        talk.node->cook.views.at(view.name).nodes[set].params.front().value =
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
