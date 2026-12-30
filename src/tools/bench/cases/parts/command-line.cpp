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

// The library's ide/command-line, as a terminal in a window holding the tabs of two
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

  // Seated in a repository of its own, the folder the case runs in, so its prompt names
  // that one, not the one the bench is built in, whose name differs a checkout.
  Seated() {
    node.files.save((std::filesystem::current_path() / ".git").string(), "gitdir: here");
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

  // The rows stay where a person scrolled them as another tab shows and as the panel
  // hides and shows again, at another width too and with rows come meanwhile, in the own
  // tab as in a conversation's; the newest show where they did, and once a line is sent.
  bench.check("CommandLine.cpp/CommandLine::fit", [](Rows &rows) {
    Seated terminal;
    const auto area = [&](glm::uvec2 extent) {
      terminal.node.port<VP_VIEW::Rect>("area").extent = extent;
      terminal.framed();
    };
    const auto wheel = [&](float turn) {
      terminal.input.given = {{.kind = Event::Kind::pointer, .at = {100.0f, 40.0f}},
                              {.kind = Event::Kind::wheel, .turn = {0.0f, turn}}};
      terminal.framed();
      terminal.input.given.clear();
      terminal.framed();
    };
    const auto shows = [&](std::string_view when) {
      rows.row(std::format("{} -> {}", when, terminal.rows()));
    };
    constexpr std::string_view focus = "panel focus terminal";
    const auto own = [&] { terminal.brought(type, {"panel", "focus", "terminal"}); };
    for (int line = 0; line < 12; ++line)
      terminal.brought(type, {"status", std::to_string(line)});
    terminal.brought(type_begin, {"ai", "#3", ""});
    for (int line = 0; line < 12; ++line)
      terminal.brought(type, {"ai", "#3", std::format("words{}", line)});
    shows("#3, its newest");
    wheel(4.0f);
    shows("#3, scrolled up");
    own();
    shows(std::format("{}, its newest", focus));
    wheel(6.0f);
    shows("the own tab, scrolled up");
    terminal.brought(type, {"ai", "#3"});
    shows("#3 again");
    area({0, 0});
    shows("the panel hidden");
    area({480, 192});
    shows("and shown");
    area({0, 0});
    area({240, 192});
    shows("hidden, and shown at half the width");
    area({480, 192});
    own();
    shows("the own tab again");
    area({0, 0});
    terminal.brought(type, {"status", "hidden"});
    area({480, 192});
    shows("a line answered while hidden");
    area({0, 0});
    area({480, 192});
    shows("its newest, hidden and shown");
  });

  // Up brings back the lines run, newest first, and down goes forward again; a press on a
  // tab, the own one's or a conversation's, is none of them.
  bench.check("CommandLine.cpp/CommandLine::recall", [](Rows &rows) {
    Seated terminal;
    const auto key = [&](const std::string &name) {
      terminal.framed({{.kind = Event::Kind::key, .down = true, .name = name},
                       {.kind = Event::Kind::key, .down = false, .name = name}});
      rows.row(std::format("{} -> {}", name, terminal.rows()));
    };
    terminal.brought(type, {"status", "one"});
    terminal.brought(type, {"status", "two"});
    terminal.brought(type, {"ai", "#3"});
    terminal.brought(type, {"panel", "focus", "terminal"});
    for (const char *const name : {"up", "up", "up", "down", "down"})
      key(name);
  });

  // A drag of the rule above the field leaves it as tall as a person says, below what the
  // line typed takes too, its caret's row in sight, and says so in one line; a drag that
  // ends where it began, and the window losing the focus, leave it as it was; and a
  // second press in a row has it grow with the line again.
  bench.check("CommandLine.cpp/CommandLine::divide", [](Rows &rows) {
    Seated terminal;
    std::vector<Event> typed;
    for (int line = 1; line <= 8; ++line) {
      typed.push_back({.kind = Event::Kind::text, .name = std::format("line{}", line)});
      if (line < 8)
        for (const bool down : {true, false}) {
          typed.push_back({.kind = Event::Kind::key, .down = down, .name = "shift"});
          if (down)
            typed.push_back({.kind = Event::Kind::key, .down = true, .name = "enter"});
        }
    }
    terminal.framed(std::move(typed));
    terminal.framed();
    const auto given = [&](std::vector<Event> events) {
      terminal.input.given = std::move(events);
      terminal.framed();
      terminal.input.given.clear();
      terminal.framed();
    };
    const auto rule = [&] {
      const VP_VIEW::Drawn drawn =
          terminal.node.port<VP_VIEW::Terminals>("terminals").back()->drawn();
      const auto found = std::ranges::find_if(drawn.rects, [](const VP_VIEW::Rect &rect) {
        return rect.extent.x == 480 && rect.extent.y <= 2;
      });
      return static_cast<float>(found->offset.y);
    };
    const auto to = [](float down) {
      return Event{.kind = Event::Kind::pointer, .at = {100.0f, down}};
    };
    const auto button = [](bool down, std::uint32_t presses = 1) {
      return Event{.kind = Event::Kind::button,
                   .down = down,
                   .name = "left",
                   .presses = down ? presses : 0};
    };
    const auto shows = [&](std::string_view when) {
      rows.row(std::format("{} -> sent {} | {}",
                           when,
                           show(std::exchange(terminal.commands.sent, {}), rows.names()),
                           terminal.rows()));
    };
    const auto drag = [&](float down) {
      given({to(rule()), button(true)});
      given({to(down)});
      given({button(false)});
    };
    shows("8 lines typed, a third of the area's rows");
    drag(188.0f);
    shows("dragged to the bottom");
    drag(100.0f);
    shows("dragged up");
    drag(rule() + 1.0f);
    shows("dragged a pixel");
    given({to(rule()), button(true)});
    given({to(188.0f)});
    given({{.kind = Event::Kind::focus, .down = false}});
    shows("dragged, and the window's focus lost");
    given({to(rule()), button(true, 1), button(false), button(true, 2), button(false)});
    shows("pressed twice in a row");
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

  // The problems of one frame, by the desk a terminal is in, or in none: a refusal of a
  // line a button sent and a fault of another view's node show in each; the refusal of a
  // line typed at the terminal vulpen was started from in no project's desk.
  bench.check("CommandLine.cpp/CommandLine::ours", [](Rows &rows) {
    for (const std::string_view desk : {":", "life", ""}) {
      Seated terminal;
      if (!desk.empty())
        terminal.node.bind.params.emplace_back("project", desk);
      terminal.node.bound();
      const auto error = [](std::string text, bool refusal, bool at_terminal) {
        return Logged{.level = Level::error,
                      .text = "{!!!} " + std::move(text),
                      .view = refusal ? "" : "wave",
                      .refusal = refusal,
                      .at_terminal = at_terminal};
      };
      terminal.commands.logged = {error("wave: a fault", false, false),
                                  error("a button's line", true, false),
                                  error("the start's own line", true, true)};
      terminal.framed();
      rows.row(std::format(
          "the desk of {} -> {}", desk.empty() ? "none" : desk, terminal.rows()));
    }
  });

  // The app's words for what to type first: while the start view hosts no project but the
  // app's own view, until a row comes or a project does, and not again once cleared.
  bench.check("CommandLine.cpp/CommandLine::greet", [](Rows &rows) {
    for (const std::string_view then : {"a line typed", "a project hosted", "cleared"}) {
      Seated terminal;
      terminal.node.bind.params.emplace_back("greeting", "`help` lists every command");
      std::map<std::string, VP::View, std::less<>> &views = terminal.node.cook.views;
      views[""] = {.name = "cli", .children = {{.name = "v"}}};
      terminal.registered.clear();
      terminal.node.bound();
      terminal.framed();
      rows.row(std::format("{}, before -> {}", then, terminal.rows()));
      if (then == "a project hosted")
        views[""].children.push_back({.name = "life"});
      if (then == "cleared")
        terminal.commands.answers = [](std::string_view) { return "\x1b[2J\x1b[H"; };
      if (then != "a project hosted")
        terminal.brought(type, {"status"});
      terminal.registered.clear();
      terminal.node.bound();
      terminal.framed();
      rows.row(std::format("{} -> {}", then, terminal.rows()));
    }
  });

  // The start view's desk and a project's, a terminal in each and a tab of a conversation
  // in each: a line begun in a conversation, as the agent begins one after a turn nobody
  // typed, comes into the desk it is addressed to, whichever shows, and no tab goes to
  // another desk; one a run before left in the wrong desk comes home. A line a press on
  // a tab sends goes to the desk of that tab.
  bench.check("CommandLine.cpp/CommandLine::chat_target, two desks", [](Rows &rows) {
    for (const std::string_view current : {"", "life"})
      for (const auto &[addressed, chat] :
           std::vector<std::pair<std::string, std::string>>{{"", "#3"},
                                                            {"life", "#5"},
                                                            {"life", "#7"},
                                                            {"", "#7"},
                                                            {"life", "#3"},
                                                            {"ide", "#7"}}) {
        Seated head;
        Seated start;
        FakeCall call;
        std::map<std::string, VP::View, std::less<>> &views = call.views;
        views["v"].name = "v";
        const auto seat = [&](Seated &terminal, std::string name, std::string project) {
          terminal.node.bind.node_name = name;
          terminal.node.bind.params = {{"on", "window"},
                                       {"sticky", "ai"},
                                       {"project", project},
                                       {"chats", project == ":" ? "3" : "5"}};
          VP::Node &node = views["v"].nodes.emplace_back();
          node.name = name;
          for (const auto &[key, value] : terminal.node.bind.params)
            node.params.push_back({key, value});
          terminal.registered.clear();
          terminal.node.bound();
        };
        seat(start, "cli.terminal", ":");
        seat(head, "life.terminal", "life");
        VP_VIEW::Terminals &chain = head.node.port<VP_VIEW::Terminals>("terminals");
        chain.insert(chain.begin(),
                     start.node.port<VP_VIEW::Terminals>("terminals").back());
        views[""] = {.name = "cli",
                     .file = "/apps/cli/view.vlp",
                     .children = {{.name = "ide", .file = "/apps/ide/view.vlp"},
                                  {.name = "life", .file = "/projects/life/view.vlp"}}};
        views["ide"] = {.name = "ide", .file = "/apps/ide/view.vlp"};
        views["life"] = {.name = "life", .file = "/projects/life/view.vlp"};
        FakeCommands commands;
        commands.now = current;
        commands.listed.emplace();
        commands.answers = [&](std::string_view line) {
          const std::vector<std::string_view> words = words_in(line);
          for (VP::Node &node : views["v"].nodes)
            if (words.size() > 4 && node.name == words[3])
              for (VP::Param &param : node.params)
                if (param.key == words[4])
                  param.value = words.size() > 5 ? words[5] : "";
          return std::string();
        };
        call.running = {
            static_cast<std::uint32_t>(std::ranges::find(head.registered, type_begin) -
                                       head.registered.begin() + 1)};
        call.words = {"ai", chat, ""};
        call.addresses = addressed;
        call.command_port = &commands;
        head.node.called(call);
        std::string held;
        for (const VP_VIEW::Terminal *const each : chain)
          held += std::format(
              " {} holds {}", each->name(), escaped(each->chats_in(views["v"])));
        rows.row(std::format("current {}, {}: type begin ai {} ->{}; sent {}",
                             escaped(current),
                             addressed,
                             chat,
                             held,
                             show(commands.sent, rows.names())));
      }
  });

  // Two graphs and two terminals of a desk, each terminal with the place of the first
  // graph, the first holding a conversation's tab too, and a graph of another desk: what
  // cli link and cli unlink send, a line at a time, each on the view as those before it
  // left it. A slip there leaves a terminal with two graphs, or a prompt naming a folder
  // the graph is not in.
  bench.check("CommandLine.cpp/CommandLine::link", [](Rows &rows) {
    constexpr std::string_view one = "d.terminal.command-line";
    constexpr std::string_view two = "d.terminal2.command-line";
    FakeCall call;
    call.views[""] = {.name = "cli", .file = "/apps/cli/view.vlp"};
    VP::View &view = call.views["v"];
    view.name = "v";
    const auto add = [&](std::string_view name, std::vector<VP::Param> params) {
      VP::Node &node = view.nodes.emplace_back();
      node.name = name;
      node.params = std::move(params);
    };
    add("d.graph.graph", {{"project", ":"}});
    add("d.graph2.graph", {{"project", ":"}});
    add("e.graph.graph", {{"project", "life"}});
    add(one, {{"on", "window"}, {"sticky", "ai"}, {"project", ":"}, {"chats", "3"}});
    add(two, {{"on", "window"}, {"sticky", "ai"}, {"project", ":"}});
    const auto wire = [&](std::string name, VP::Endpoint from, VP::Endpoint to) {
      view.connections.push_back(
          {.name = std::move(name), .from = std::move(from), .to = {std::move(to)}});
    };
    wire("graphs", {"d.graph.graph", "graphs"}, {"d.graph2.graph", "graphs"});
    wire("graphs2", {"d.graph2.graph", "graphs"}, {"d.docking", "graphs"});
    wire("graphs3", {"e.graph.graph", "graphs"}, {"e.docking", "graphs"});
    wire("place", {"d.graph.graph", "place"}, {std::string(one), "place"});
    view.connections.back().to.push_back({std::string(two), "place"});
    view.connections.back().to.push_back({"d.menus", "place"});
    Seated first;
    Seated second;
    // As a line that changed the view binds them, the place of each as its graph says it.
    const auto bind = [&](Seated &terminal, std::string_view name) {
      FakeBind &to = terminal.node.bind;
      to.node_name = name;
      to.in_view = view;
      to.params.clear();
      const std::string_view graph = connection_into(view, name, "place")->from.node;
      VP_VIEW::Place &place = terminal.node.port<VP_VIEW::Place>("place");
      place = {.folder = "/repo/game", .graph = std::string(graph)};
      for (const VP::Node &node : view.nodes)
        for (const VP::Param &param : node.params)
          if (node.name == name)
            to.params.emplace_back(param.key, param.value);
          else if (node.name == graph && param.key == "linked" &&
                   param.value == tab_key(name))
            place.linked = name;
      terminal.registered.clear();
      terminal.node.bound();
    };
    const auto bind_both = [&] {
      bind(second, two);
      bind(first, one);
      first.node.port<VP_VIEW::Terminals>("terminals")
          .push_back(second.node.port<VP_VIEW::Terminals>("terminals").back());
    };
    FakeCommands commands;
    commands.now = "";
    commands.listed.emplace();
    // The lines it sends change the view, as the engine has them, a connection made with
    // no name taking one of its own.
    std::size_t named = 1;
    commands.answers = [&](std::string_view line) {
      const std::vector<std::string_view> words = words_in(line);
      const auto end = [](std::string_view port) {
        const std::size_t dot = port.rfind('.');
        return VP::Endpoint{std::string(port.substr(0, dot)),
                            std::string(port.substr(dot + 1))};
      };
      if (words[1] == "param") {
        for (VP::Node &node : view.nodes)
          if (node.name == words[3]) {
            std::erase_if(node.params,
                          [&](const VP::Param &param) { return param.key == words[4]; });
            if (words[2] == "set")
              node.params.push_back({std::string(words[4]), std::string(words[5])});
          }
      } else if (words[1] == "disconnect") {
        std::erase_if(view.connections, [&](const VP::Connection &connection) {
          return connection.name == words[2];
        });
      } else if (words[1] == "connect") {
        const std::size_t from = words[2].find('.') == words[2].npos ? 3 : 2;
        VP::Connection &made = view.connections.emplace_back();
        made.name = from == 3 ? std::string(words[2]) : std::format("place{}", ++named);
        made.from = end(words[from]);
        for (std::size_t at = from + 1; at < words.size(); ++at)
          made.to.push_back(end(words[at]));
      }
      return std::string();
    };
    call.command_port = &commands;
    for (const std::string_view line : {"link",
                                        "link d.terminal2.command-line",
                                        "link d.terminal.command-line d.graph2.graph",
                                        "link d.terminal2.command-line d.graph.graph",
                                        "link d.terminal2.command-line d.graph2.graph",
                                        "link d.terminal.command-line d.graph.graph",
                                        "unlink d.graph2.graph",
                                        "unlink",
                                        "unlink d.graph.graph",
                                        "link #3",
                                        "link nothing",
                                        "link d.terminal.command-line nowhere.graph",
                                        "link d.terminal.command-line e.graph.graph",
                                        "link d.terminal.command-line d.graph.graph "
                                        "more"}) {
      bind_both();
      const std::vector<std::string_view> words = words_in(line);
      const std::string_view usage =
          words[0] == "link" ? "cli link [<value>...]" : "cli unlink [<value>]";
      call.running = {static_cast<std::uint32_t>(
          std::ranges::find(first.registered, usage) - first.registered.begin() + 1)};
      call.words.assign(words.begin() + 1, words.end());
      call.replies.clear();
      commands.sent.clear();
      std::string answer;
      try {
        first.node.called(call);
        for (const std::string &reply : call.replies)
          answer += reply;
      } catch (...) {
        answer = thrown();
      }
      rows.row(std::format("cli {} -> {}; sent {}",
                           line,
                           escaped(answer),
                           show(commands.sent, rows.names())));
    }
  });

  // A conversation's line runs for the desk of the terminal it runs in, whichever shows:
  // a press on its tab, and the one that starts a conversation; any other line for the
  // view lines go to.
  bench.check("CommandLine.cpp/CommandLine::address", [](Rows &rows) {
    for (const std::string_view desk : {":", "life"})
      for (const std::string_view current : {"", "life", "inner"}) {
        Seated terminal;
        std::map<std::string, VP::View, std::less<>> &views = terminal.node.cook.views;
        views[""] = {.name = "cli", .children = {{.name = "life"}}};
        views["life"] = {.name = "life", .children = {{.name = "inner"}}};
        views["inner"] = {.name = "inner"};
        terminal.node.bind.params.emplace_back("project", desk);
        terminal.node.bind.params.emplace_back("starts", "/new");
        terminal.commands.now = current;
        terminal.commands.kept.emplace();
        terminal.registered.clear();
        terminal.node.bound();
        terminal.framed();
        for (const std::vector<std::string> &words :
             std::vector<std::vector<std::string>>{{"ai", "#3"}, {"status"}}) {
          terminal.commands.sent.clear();
          terminal.brought(type, words);
          rows.row(std::format("the desk of {}, {} current, {} -> sent {}",
                               desk,
                               escaped(current),
                               words.front(),
                               show(terminal.commands.sent, rows.names())));
        }
        rows.row(std::format("the desk of {}, {} current, a new one -> {}",
                             desk,
                             escaped(current),
                             escaped(terminal.node.port<VP_VIEW::Terminals>("terminals")
                                         .back()
                                         ->new_chat_line())));
      }
  });

  // The tabs as claude works in two conversations, one of them named: the # of each turns
  // while it works behind another tab, all in step, stands still while its claude asks
  // the person and while its tab shows, and is its own again once its turn is done; no
  // label changes its length by it.
  bench.check("CommandLine.cpp/CommandLine::chat_label", [](Rows &rows) {
    Seated terminal;
    const auto tabs = [&](std::string_view when) {
      std::string labels;
      for (const VP_VIEW::Item &item : terminal.node.port<VP_VIEW::Items>("tabs"))
        labels.append(labels.empty() ? "" : " | ").append(item.label);
      rows.row(std::format("{} -> {}", when, labels));
    };
    const auto frames = [&](std::string_view when) {
      for (const std::uint64_t frame : {29, 59, 89, 119}) {
        terminal.node.cook.frame = frame;
        terminal.framed();
        tabs(std::format("{}, frame {}", when, frame + 1));
      }
    };
    terminal.brought("type name <value>...", {"#5", "a", "#tag"});
    tabs("none works");
    terminal.brought("type wait [<value>...]", {"cli.agent", "#3", "#5=2.1k"});
    frames("both work");
    terminal.brought("type asks [<value>...]", {"cli.agent", "#3"});
    frames("#3 asks");
    terminal.brought("type asks [<value>...]", {});
    terminal.brought("type wait [<value>...]", {"cli.agent", "#3"});
    frames("#5 is done");
    terminal.brought("type wait [<value>...]", {"cli.agent"});
    frames("neither works");
    terminal.brought("type wait [<value>...]", {"cli.agent", "#3", "#5=2.1k"});
    terminal.brought(type_begin, {"ai", "#3", ""});
    frames("both work, #3 shown");
  });

  // The lines the conversation shown changed, at the strip's end: taken back to none, of
  // one behind another tab, and what the line refuses.
  bench.check("CommandLine.cpp/CommandLine::show_changed", [](Rows &rows) {
    Seated terminal;
    const auto told = [&](std::vector<std::string> words) {
      const std::string what = joined(words, " ");
      const std::string got =
          terminal.brought("type changed <value>...", std::move(words));
      if (got.starts_with("throws"))
        return rows.row(std::format("{} -> {}", what, got));
      std::string ends;
      for (const VP_VIEW::Item &item : terminal.node.port<VP_VIEW::Items>("tabs"))
        if (item.end)
          ends += std::format(" [{}] {} of it lit in {}, sends {};",
                              item.label,
                              item.lit,
                              VP_VIEW::role_names[item.role.value_or(0)],
                              item.command);
      rows.row(std::format("{} ->{}", what, ends.empty() ? " none" : ends));
    };
    told({"#3", "120", "4"});
    terminal.brought(type_begin, {"ai", "#3", ""});
    told({"#5", "9", "9"});
    told({"#3", "121", "0"});
    told({"#3", "0", "0"});
    told({"#3", "120"});
    told({"3", "120", "4"});
    told({"#3", "120", "-4"});
  });

  // Tab after ai # lists the conversations the line ai # answers, and no more of what ai
  // says; after digits those they begin, a number their words name aside; one that fits
  // alone is finished; and a # after another word is no conversation's.
  bench.check("CommandLine.cpp/CommandLine::complete_chat", [](Rows &rows) {
    for (const std::string_view held :
         {"* #77 just now 3 turns tabs: as #75 said\n  #75 2 h ago 1 turn a flower\n  "
          "#8 3 h ago 1 turn wave\n  older: #7 #3\n",
          "  #75 2 h ago 1 turn a flower\n",
          "no conversation is held in this desk\n"})
      for (const std::string_view line :
           {"ai #", "ai #7", "ai #75", "ai #9", "ai so #", "status #"}) {
        Seated terminal;
        terminal.commands.answers = [&](std::string_view sent) {
          return sent.starts_with("ai # (") ? std::string(held) : std::string();
        };
        std::vector<Event> events;
        for (const char byte : line)
          events.push_back({.kind = Event::Kind::text, .name = std::string(1, byte)});
        events.push_back({.kind = Event::Kind::key, .down = true, .name = "tab"});
        terminal.commands.sent.clear();
        terminal.framed(std::move(events));
        rows.row(std::format("{} of {} -> {}; sent {}",
                             line,
                             escaped(held.substr(0, 6)),
                             terminal.rows(),
                             show(terminal.commands.sent, rows.names())));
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
