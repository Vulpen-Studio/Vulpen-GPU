#include "command-line/CommandLine.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/command-line, as a terminal in a window holding the tabs of two
// conversations beside its own: which tab a line brought from elsewhere runs in, and so
// whose rows its answer joins. A slip there answers one conversation among another's
// rows (F-404). And when it reads the files whose IDs it links again.

namespace VP::bench {

namespace {

// The terminal in view v, a window 60 cells wide and 12 tall, its own tab shown, whose
// commands all answer that they ran.
struct Seated {
  Running<CommandLine> node{
      {{"on", "window"}, {"sticky", "ai"}, {"chats", "3,5"}, {"title", "terminal"}}};
  FakeCommands commands;
  FakeInput input;
  std::vector<std::string>
      registered; // usages, numbered from 1 as the engine's come first

  Seated() {
    node.bind.registers = [this](std::string_view usage, std::string_view) {
      registered.emplace_back(usage);
      return Command{static_cast<std::uint32_t>(registered.size())};
    };
    commands.now = "";
    commands.logged.emplace();
    commands.listed = {"ai [<value>...]", "status", "type <value>..."};
    commands.answers = [](std::string_view line) { return std::format("ran {}", line); };
    node.bind.node_name = "terminal";
    node.bind.view_named = "v";
    node.port<VP_VIEW::Rect>("area") = {.offset = {0, 0}, .extent = {480, 192}};
    node.port<VP_VIEW::Metrics>("font").font.cell = {8, 16};
    node.port<VP_VIEW::Typed>("typed").focus = "terminal";
    node.bound();
    VP::View view;
    view.name = "v";
    VP::Node &held = view.nodes.emplace_back();
    held.name = "terminal";
    for (const auto &[key, value] : node.bind.params)
      held.params.push_back({key, value});
    node.cook.views.emplace("v", std::move(view));
    node.cook.size = {480, 192};
    node.cook.command_port = &commands;
    node.cook.input_port = &input;
    node.cook.file_port = &node.files;
    framed();
  }

  // A frame of these events.
  void framed(std::vector<Event> events = {}) {
    node.port<VP_VIEW::Typed>("typed").events = std::move(events);
    ++node.cook.frame;
    node.cooked();
  }

  // control with a key, let go again.
  void chord(const std::string &key) {
    framed({{.kind = Event::Kind::key, .down = true, .name = "control"},
            {.kind = Event::Kind::key, .down = true, .name = key},
            {.kind = Event::Kind::key, .down = false, .name = "control"}});
  }

  // Its command of a usage with words, as a line of the view runs it: type runs a line
  // here, type begin shows the tab of the conversation the line names. Its refusal, else
  // the rows shown then.
  std::string brought(std::string_view usage, std::vector<std::string> words) {
    FakeCall call;
    call.running = {static_cast<std::uint32_t>(std::ranges::find(registered, usage) -
                                               registered.begin() + 1)};
    call.words = std::move(words);
    call.views = node.cook.views;
    call.command_port = &commands;
    try {
      node.called(call);
      framed();
      framed();
    } catch (...) {
      return thrown();
    }
    return rows();
  }

  // The rows it shows, from the top, each the text of its labels from the left.
  std::string rows() {
    const std::vector<VP_VIEW::Terminal *> &chain =
        node.port<VP_VIEW::Terminals>("terminals");
    const VP_VIEW::Drawn drawn = chain.back()->drawn();
    std::map<std::pair<int, int>, std::string> labels;
    for (const VP_VIEW::Label &label : drawn.labels) {
      std::string &text = labels[{label.offset.y, label.offset.x}];
      for (const VP_VIEW::Character &each :
           drawn.characters.subspan(label.first, label.count))
        text += static_cast<char>(each.code);
    }
    std::string rows;
    for (const auto &[at, text] : labels)
      rows.append(rows.empty() ? "" : " / ").append(text);
    return rows;
  }
};

constexpr std::string_view type = "type <value>...";
constexpr std::string_view type_begin = "type begin [<value>...]";

// A terminal in a window whose complete the terminal vulpen started from answers, from a
// folder of files, as Tab asks it in a run.
struct Completing {
  Seated terminal;
  Running<CommandLine> prompt{{{"on", "terminal"}}};
  std::filesystem::path folder;

  explicit Completing(const Rows &rows)
      : folder(planted(rows,
                       {"my dir/inner one.txt=",
                        "my notes.txt=",
                        "mine.txt=",
                        "other one.txt=",
                        "plain.txt="})) {
    prompt.bound();
    terminal.commands.listed = {
        "ai [<value>...]", "status", "open <file>", "cd <folder>"};
    terminal.commands.answers = [this](std::string_view line) {
      const std::string_view asked = line.substr(0, line.find(" (typed at "));
      if (!asked.starts_with("complete "))
        return std::format("ran {}", asked);
      FakeCall call;
      call.running = {1}; // help, complete, clear, in the order bind registers them
      for (const std::string_view word : words_in(asked.substr(asked.find(' '))))
        call.words.emplace_back(word);
      call.from = folder;
      call.command_port = &terminal.commands;
      call.file_port = &prompt.files;
      prompt.called(call);
      std::string answer;
      for (const std::string &reply : call.replies)
        answer.append(reply).append("\n");
      return answer;
    };
  }

  // The line typed, a break where it holds one, and Tab, as many times as said: the line
  // then, and what Tab listed.
  std::string tabbed(std::string_view line, std::size_t tabs) {
    const auto key = [](std::string name, bool down = true) {
      return Event{.kind = Event::Kind::key, .down = down, .name = std::move(name)};
    };
    std::vector<Event> events;
    for (const char byte : line)
      if (byte == '\n')
        events.insert(events.end(), {key("shift"), key("enter"), key("shift", false)});
      else
        events.push_back({.kind = Event::Kind::text, .name = std::string(1, byte)});
    for (std::size_t tab = 0; tab < tabs; ++tab)
      events.push_back(key("tab"));
    terminal.framed(std::move(events));
    return terminal.rows();
  }
};

} // namespace

void cases(Bench &bench) {
  // A line for a conversation runs in that conversation's tab and answers there, and one
  // for none in the own tab, whether the tab shown types a line or searches its rows.
  for (const bool searching : {false, true})
    bench.check(
        std::format("CommandLine.cpp/CommandLine::run_brought, {}",
                    searching ? "a search open" : "a line typed"),
        [searching](Rows &rows) {
          Seated terminal;
          rows.row("begin ai #3 -> " + terminal.brought(type_begin, {"ai", "#3", ""}));
          if (searching)
            terminal.chord("f");
          rows.row("ai #5 /stop -> " + terminal.brought(type, {"ai", "#5", "/stop"}));
          rows.row("status -> " + terminal.brought(type, {"status"}));
          for (const std::string_view chat : {"#3", "#5"})
            rows.row(
                std::format("the tab of {} -> {}",
                            chat,
                            terminal.brought(type_begin, {"ai", std::string(chat), ""})));
          rows.row("the own tab -> " + terminal.brought(type_begin, {}));
        });

  // The files its ids param names are read at once where they are others, and the same
  // ones again after an edit, but at most every two seconds, as a drag edits each frame.
  // They are missing here, so each reading of them warns.
  bench.check("CommandLine.cpp/CommandLine::read_ids", [](Rows &rows) {
    Seated terminal;
    const auto framed = [&](std::string_view when, double seconds, bool bound) {
      terminal.node.cook.clock = seconds;
      terminal.node.cook.said.clear();
      if (bound)
        terminal.node.bound();
      terminal.framed();
      rows.row(
          std::format("{} -> {}", when, show(terminal.node.cook.said, rows.names())));
    };
    terminal.node.bind.params.emplace_back("ids", "one.md");
    framed("a file named", 1.0, true);
    framed("an edit the frame after", 1.1, true);
    framed("no edit since", 2.9, false);
    framed("two seconds after the first reading", 3.0, false);
    framed("no edit for long", 9.0, false);
    framed("an edit then", 9.1, true);
    terminal.node.bind.params.back().second = "two.md";
    framed("another file named at once", 9.2, true);
  });

  // Two desks beside each other and a terminal of none, as the view in use goes from one
  // to the other, into a view inside a project and back: a desk's terminal keeps to its
  // own desk's folder, in its prompt and on its tab, and one of no desk follows; the log
  // keeps to the view in use, whichever terminal tells it.
  bench.check("CommandLine.cpp/CommandLine::follow", [](Rows &rows) {
    const std::filesystem::path top = std::filesystem::current_path();
    const auto view = [&](std::string name, std::string_view folder) {
      return VP::View{.name = std::move(name), .file = top / folder / "view.vlp"};
    };
    for (const std::string_view desk : {":", "life", ""}) {
      Seated terminal;
      std::map<std::string, VP::View, std::less<>> &views = terminal.node.cook.views;
      VP::View start = view("cli", "cli");
      start.children = {{.name = "life"}, {.name = "wave"}};
      VP::View life = view("life", "projects/life");
      life.children = {{.name = "inner"}};
      views.emplace("", std::move(start));
      views.emplace("life", std::move(life));
      views.emplace("inner", view("inner", "projects/life/inner"));
      views.emplace("wave", view("wave", "projects/wave"));
      if (!desk.empty())
        terminal.node.bind.params.emplace_back("project", desk);
      terminal.node.bound();
      terminal.commands.kept.emplace();
      for (const std::string_view current : {"", "life", "inner", "wave", ""}) {
        terminal.commands.now = current;
        terminal.framed();
        rows.row(std::format("the desk of {}, {} in use -> {} | {} | the log keeps to {}",
                             desk.empty() ? "none" : desk,
                             current.empty() ? "the start view" : current,
                             terminal.node.port<VP_VIEW::Items>("tabs").front().label,
                             terminal.rows(),
                             show(*terminal.commands.kept, rows.names())));
      }
    }
  });

  // Tab finishes a word, or lists what it may become: a name holding a blank in quotes,
  // which stay open in a folder, and a word on a later row of a line as on its first.
  bench.check("CommandLine.cpp/CommandLine::complete_word", [](Rows &rows) {
    for (const auto &[line, tabs] :
         std::vector<std::pair<std::string, std::size_t>>{{"open pl", 1},
                                                          {"open oth", 1},
                                                          {"open \"oth", 1},
                                                          {"open \"other one.txt\"", 1},
                                                          {"open \"my ", 1},
                                                          {"open m", 1},
                                                          {"open \"my d", 1},
                                                          {"open \"my d", 2},
                                                          {"open \"my dir/inner o", 1},
                                                          {"cd my", 1},
                                                          {"status\nopen pl", 1},
                                                          {"open pl\nsta", 1},
                                                          {"ai so\nand", 1},
                                                          {"open \"\"", 1},
                                                          {"open none", 1}})
      rows.row(std::format(
          "{}, {} -> {}", escaped(line), tabs, Completing(rows).tabbed(line, tabs)));
  });
}

} // namespace VP::bench
