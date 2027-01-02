#pragma once

#include "baseclasses/Log.h"
#include "baseclasses/Platform.h"
#include "contracts/Editors.h"
#include "contracts/Font.h"
#include "contracts/Graphs.h"
#include "contracts/Place.h"
#include "contracts/Rect.h"
#include "contracts/Seats.h"
#include "contracts/Terminals.h"
#include "contracts/Typed.h"
#include "runtime/Commands.h"
#include "runtime/Edits.h"
#include "runtime/Manifest.h"
#include "runtime/Text.h"
#include "runtime/View.h"
#include "shared/Chains.h"
#include "shared/Connections.h"
#include "shared/Links.h"
#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A desk of the ide as a person's lines meet it, with no GPU and no window: the ide's own
// manifest, with the files of lines its desks part lays a desk by, each line run by the
// engine's own command port and edits, so what those refuse is refused here; and the
// docking part bound again with the view each line leaves and cooked until it sends no
// more, as the engine does a frame at a time. The parts beside it are played: an editor,
// a graph and a terminal for each the view chains, which hold what their params, and the
// lines a story sends them, give them.

namespace VP::bench {

class PlayedEditor final : public VP_VIEW::Editor {
public:
  using Handed = VP_VIEW::Editor; // what the chain holds it as
  std::string node;
  std::string shows_as; // its kind
  std::optional<std::string> desk;
  std::vector<std::string> files;
  std::string front;
  bool edited = false;
  std::string opened; // the file its param named last

  const std::string &name() const override {
    return node;
  }
  bool holds(std::string_view path) const override {
    return std::ranges::find(files, path) != files.end();
  }
  std::size_t count() const override {
    return files.size();
  }
  std::string_view shown() const override {
    return front;
  }
  bool changed() const override {
    return edited;
  }
  const VP_VIEW::Items &tabs() const override {
    _tabs.clear();
    for (const std::string &file : files)
      _tabs.push_back({.command = std::format("open {}", file),
                       .current = file == front,
                       .move = std::format("tab move {}", file)});
    return _tabs;
  }
  std::string_view unsaved() const override {
    return edited ? std::string_view(front) : std::string_view();
  }
  void show(FilePort &, std::string_view path, File) override {
    open(std::string(path));
  }
  void write(Call &, bool) override {
    unanswered("editor", "write");
  }
  void close(Call &, std::string_view, bool) override {
    unanswered("editor", "close");
  }
  void close_beside(Call &, std::string_view, VP_VIEW::Beside) override {
    unanswered("editor", "close_beside");
  }
  void find(Call &) override {
    unanswered("editor", "find");
  }
  void move(std::string_view, std::string_view) override {
    unanswered("editor", "move");
  }
  std::span<const std::string> rows() const override {
    return {};
  }
  std::pair<std::size_t, std::size_t> caret() const override {
    return {};
  }
  void
  reveal(FilePort &, std::string_view, std::size_t, std::size_t, std::size_t) override {
    unanswered("editor", "reveal");
  }
  const std::optional<std::string> &project() const override {
    return desk;
  }
  std::span<const VP_VIEW::Save> saves() const override {
    return {};
  }
  std::string_view kind() const override {
    return shows_as;
  }
  void open(const std::string &file) {
    if (!holds(file))
      files.push_back(file);
    front = file;
  }
  void let_go(std::string_view file) {
    std::erase(files, file);
    if (front == file)
      front = files.empty() ? std::string() : files.back();
  }

private:
  mutable VP_VIEW::Items _tabs; // as last asked
};

class PlayedGraph final : public VP_VIEW::Graph {
public:
  using Handed = VP_VIEW::Graph;
  std::string node;
  std::string shows_as;
  std::optional<std::string> desk;
  VP_VIEW::Place at;

  const std::string &name() const override {
    return node;
  }
  bool focused(std::string_view focus) const override {
    return focus == node;
  }
  const VP_VIEW::Place &place() const override {
    return at;
  }
  const std::string &ini() const override {
    return _none;
  }
  bool saved() override {
    return false;
  }
  void take(std::string_view) override {}
  void select(Call &) override {}
  void selected(Call &) override {}
  void find(Call &) override {}
  void cd(Call &) override {}
  void show_path(Call &) override {}
  void arrange(Call &) override {}
  const std::optional<std::string> &project() const override {
    return desk;
  }
  void pin(Call &) override {}
  void preview(Call &) override {}
  std::string_view kind() const override {
    return shows_as;
  }

private:
  std::string _none;
};

class PlayedTerminal final : public VP_VIEW::Terminal {
public:
  using Handed = VP_VIEW::Terminal;
  std::string node;
  std::string paired;     // the graph whose place it shows
  bool goes_with = false; // that graph, linked with it
  std::string shows_as;
  std::optional<std::string> desk;
  std::size_t front = 0;
  std::filesystem::path typed_in; // its drafts' folder

  const std::string &name() const override {
    return node;
  }
  const std::string &graph() const override {
    return paired;
  }
  bool linked() const override {
    return goes_with;
  }
  void type(Call &, VP_VIEW::Typing) override {}
  void wait_for(const View &, std::span<const std::string_view>) override {}
  const std::optional<std::string> &project() const override {
    return desk;
  }
  std::string_view chats_in(const View &view) const override {
    return param_in(view, "chats");
  }
  std::size_t shown() const override {
    return front;
  }
  std::string chat_line(std::size_t chat) const override {
    return std::format("ai #{}", chat);
  }
  void asks_for(std::span<const std::string_view>) override {}
  std::string new_chat_line() const override {
    return "ai /new";
  }
  bool answers(std::uint64_t) const override {
    return false;
  }
  const std::filesystem::path &drafts() const override {
    return typed_in;
  }
  std::filesystem::path draft(std::size_t chat) const override {
    return typed_in / std::format("{}.txt", chat);
  }
  VP_VIEW::Drawn drawn() const override {
    return {};
  }
  std::string_view kind() const override {
    return shows_as;
  }

private:
  // A param of its own, which the view as written keeps at the terminal it is inside.
  std::string_view param_in(const View &view, std::string_view key) const {
    const std::size_t dot = node.rfind('.');
    for (const auto &[holder, kept] :
         {std::pair(std::string_view(node), std::string(key)),
          std::pair(std::string_view(node).substr(0, dot),
                    std::format("{}.{}", node.substr(dot + 1), key))})
      if (const auto found = std::ranges::find(view.nodes, holder, &Node::name);
          found != view.nodes.end())
        if (const Param *const param = found->param(kept))
          return param->value;
    return {};
  }
};

// The start view, named by none, which hosts the projects a story names, and the ide
// beside it, each as the lines so far left it, and as the next frame runs it.
class DeskViews final : public NoViews {
public:
  DeskViews(FilePort &files, Recipes &recipes, View ide)
      : NoViews(files), _recipes(recipes) {
    _start.name = "cli";
    _start.children.push_back({.name = "ide"});
    replace("ide", std::move(ide));
  }
  bool changed = false; // since the case last bound with it

  View &start() {
    return _start;
  }
  const View *find(std::string_view name) override {
    return name.empty() ? &_start : name == "ide" ? _ide.get() : nullptr;
  }
  const View *unfolded(std::string_view name) override {
    return name.empty() ? &_start : name == "ide" ? _flat.get() : nullptr;
  }
  std::vector<std::string> names() override {
    return {"", "ide"};
  }
  // As Views takes one: the view before it goes, so nothing may read it past a line.
  void replace(std::string_view name, View view) override {
    if (name != "ide")
      throw std::logic_error("the bench's desk edits the ide alone");
    auto flat = std::make_unique<View>(Manifest::flatten(view, _recipes));
    _ide = std::make_unique<View>(std::move(view));
    _flat = std::move(flat);
    changed = true;
  }
  void unfolds(const View &view) override {
    Manifest::flatten(view, _recipes);
  }
  std::optional<std::string> host_of(std::string_view name) override {
    return name == "ide" ? std::optional<std::string>("") : std::nullopt;
  }
  std::vector<std::string> beside(std::string_view) override {
    std::vector<std::string> names;
    for (const Child &child : _start.children)
      if (child.name != "ide")
        names.push_back(child.name);
    return names;
  }
  bool played() override {
    return false;
  }

private:
  Recipes &_recipes;
  View _start;
  std::unique_ptr<View> _ide;
  std::unique_ptr<View> _flat;
};

// The desk's top node, and the docking in it.
inline constexpr std::string_view desk_name = "cli";
inline constexpr std::string_view desk_node = "ide.desks.cli";
inline constexpr std::string_view desk_docking = "ide.desks.cli.docking";
// The docking seating the desks beside each other, and the panel holding the start
// view's.
inline constexpr std::string_view room_docking = "ide.room.docking";
inline constexpr std::string_view room_panel = "ide.room.desks-panel";

// A desk with the part Docking in it, which the engine's port hands its commands.
template <class Docking> class Desk final : public CommandHandler {
public:
  // docking: the one it runs, by its node.
  Desk(const Rows &rows, Recipes &recipes, const View &ide, std::string_view docking)
      : _docking(docking), _kinds(kinds(rows.repo(), desk_name, ":")),
        _views(_files, recipes, ide), _commands(_log, _files, _processes) {
    _commands.look_in(_views);
    _edits.emplace(_commands, _views);
    // The lines the docking sends the parts beside it, which take them here.
    _focus = _commands.add("focus <node>", "gives a node the keys", *this);
    _close = _commands.add("close <file>", "closes a file", *this);
    _tab = _commands.add("tab new <node>", "opens a file with no name", *this);
    _open = _commands.add("open <file>", "shows a file an editor holds", *this);
    _ai = _commands.add("ai <value>...", "the conversations' lines", *this);
    _type = _commands.add("type begin", "shows a terminal's own tab", *this);
    _unlink = _commands.add("cli unlink <node>", "parts a graph and a terminal", *this);
    swap();
  }

  // The ide with desks laid in it, by its own files, as its desks part lays them: the
  // start view's in the room's panel, and one for each project given in a panel of its
  // own, desks2-panel the first, which a story's panel move seats as that part's does.
  static View laid(const Rows &rows,
                   Recipes &recipes,
                   std::span<const std::string_view> projects = {}) {
    SandboxFiles files;
    View ide = files.as_written((app_folder(rows.repo()) / "view.vlp").string());
    ide.name = "ide";
    const Log log{Level::error, "bench"};
    NoProcesses processes;
    DeskViews views(files, recipes, std::move(ide));
    Commands commands(log, files, processes);
    commands.look_in(views);
    const Edits edits(commands, views);
    const auto lay = [&](std::string_view desk,
                         std::string_view view,
                         std::string_view seat) {
      const std::string node = std::format("ide.desks.{}", desk);
      commands.run(std::format("ide: node add {}", node));
      for (const Kind &kind : kinds(rows.repo(), desk, view))
        for (const std::string &line : kind.lines)
          commands.run("ide: " + line);
      if (seat != room_panel)
        commands.run(std::format("ide: node add {} recipe=panel param=bar.size=0", seat));
      commands.run(std::format("ide: connect {0}-desk {1}.bar.rest {2}.dock.split.area "
                               "{2}.docking.area {2}.whole.area",
                               desk,
                               seat,
                               node));
      if (seat != room_panel)
        commands.run(std::format(
            "ide: connect {0}.tabs ide.desks.{0}-tabs {1}.tabs.items", desk, seat));
    };
    lay(desk_name, ":", room_panel);
    for (std::size_t at = 0; at < projects.size(); ++at)
      lay(projects[at], projects[at], std::format("ide.room.desks{}-panel", at + 2));
    return *views.find("ide");
  }

  // A line as a person types it to the ide, or a word of the story's own: swap, the
  // docking's code swapped or the run started again, so what it remembered goes; files
  // <editor> <file>..., what an editor holds; changed <editor>, its file typed in; host
  // <view>, a project hosted; draft <terminal> <chat> <word>, typed in a conversation's
  // tab; room <width> <height>, the room the docks have; and point <x> <y>, press and
  // release, the pointer's, an event a frame. What it answered, every line it and the
  // frames after it sent, and where each panel shows then.
  std::string step(const std::string &line) {
    _commands.frame();
    _sent.clear();
    _wired = _views.find("ide")->connections;
    std::string answer;
    if (!own_word(line))
      try {
        answer = shortened(_commands.run("ide: " + in_full(line)));
      } catch (const std::exception &refused) {
        answer = std::format("refused: {}", shortened(refused.what()));
      }
    _commands.frame();
    take_sent();
    if (!_sent.empty() && !own_word_of(line).has_value())
      _sent.erase(_sent.begin()); // the line itself
    std::string text = std::format("-> {}", escaped(answer));
    if (!_sent.empty())
      text += "; sends " + said();
    _sent.clear();
    settle();
    if (!_sent.empty())
      text += "; then " + said();
    return text + "; " + layout();
  }

private:
  // A file of a desk's lines, as they lay the desk cli, named for the kind it adds.
  struct Kind {
    std::string name;
    std::vector<std::string> lines;
  };

  static std::filesystem::path app_folder(const std::filesystem::path &repo) {
    return repo / "src" / "runtime" / "recipes" / "vulpen" / "ide";
  }
  static std::vector<Kind>
  kinds(const std::filesystem::path &repo, std::string_view desk, std::string_view view) {
    std::vector<Kind> all;
    for (const char *const name :
         {"docks", "tree", "editor", "graph", "output", "terminal"}) {
      std::string text =
          Files::text((app_folder(repo) / std::format("{}.log", name)).string());
      replaced(text, "{desk}", desk);
      replaced(text, "{view}", view);
      Kind &kind = all.emplace_back(name);
      std::istringstream lines(text);
      for (std::string line; std::getline(lines, line);) {
        if (line.ends_with('\r')) // as git checks a text out on Windows
          line.pop_back();
        if (!line.empty() && !line.starts_with('#'))
          kind.lines.push_back(line);
      }
    }
    return all;
  }
  static std::string &
  replaced(std::string &text, std::string_view word, std::string_view by) {
    for (std::size_t at = text.find(word); at != std::string::npos;
         at = text.find(word, at + by.size()))
      text.replace(at, word.size(), by);
    return text;
  }
  // The desk's node as ~ in a story, and in what it tells; and <cwd>/ as a row has the
  // folder a case runs in, ended as the system ends one, as a tab is named by its file's
  // path to the letter.
  static std::string in_full(std::string line) {
    return replaced(replaced(line, "~", desk_node),
                    "<cwd>/",
                    (std::filesystem::current_path() / "").string());
  }
  static std::string shortened(std::string text) {
    return replaced(text, desk_node, "~");
  }

  void command(Call &call) override {
    const std::string word =
        call.arguments().empty() ? std::string() : std::string(call.arguments().front());
    if (call.is(_focus)) {
      _focused = word;
    } else if (call.is(_close)) {
      for (auto &[node, editor] : _editors)
        if (editor.holds(word)) {
          editor.let_go(word);
          break;
        }
    } else if (call.is(_open)) {
      for (auto &[node, editor] : _editors)
        if (editor.holds(word))
          editor.front = word;
    } else if (call.is(_tab)) {
      if (const auto editor = _editors.find(word); editor != _editors.end())
        editor->second.open(std::format("/untitled-{}", ++_untitled));
      else
        throw std::runtime_error(std::format("{} is no editor", word));
    } else if (call.is(_unlink)) {
      call.commands().send(std::format("param unset {} {}", word, linked_param));
    } else if (call.is(_ai) && word.starts_with('#')) {
      const std::string chat = word.substr(1);
      for (auto &[node, terminal] : _terminals)
        if (std::format(",{},", terminal.chats_in(*_views.find("ide")))
                .find(std::format(",{},", chat)) != std::string::npos)
          terminal.front = std::stoul(chat);
    }
  }

  static std::optional<std::string_view> own_word_of(std::string_view line) {
    for (const std::string_view word : {"swap",
                                        "files ",
                                        "changed ",
                                        "host ",
                                        "draft ",
                                        "room ",
                                        "point ",
                                        "press",
                                        "release"})
      if (line.starts_with(word))
        return word;
    return std::nullopt;
  }
  bool own_word(const std::string &line) {
    const std::optional<std::string_view> word = own_word_of(line);
    if (!word)
      return false;
    std::istringstream words(in_full(line.substr(word->size())));
    if (*word == "swap")
      swap();
    else if (*word == "press" || *word == "release")
      _input.given = {{.kind = Event::Kind::button,
                       .down = *word == "press",
                       .name = "left",
                       .presses = *word == "press" ? 1u : 0u}};
    else if (*word == "room ") {
      words >> _room.extent.x >> _room.extent.y;
      _part->template port<VP_VIEW::Rect>("area") = _room;
    } else if (*word == "point ") {
      glm::vec2 at{};
      words >> at.x >> at.y;
      _input.given = {{.kind = Event::Kind::pointer, .at = at}};
    } else {
      std::string first;
      words >> first;
      if (*word == "host ")
        _views.start().children.push_back({.name = first});
      else if (*word == "changed ")
        _editors.at(first).edited = true;
      else if (*word == "draft ") {
        PlayedTerminal &terminal = _terminals.at(first);
        std::string chat, text;
        words >> chat >> text;
        Files::save(terminal.draft(std::stoul(chat)).string(), text);
      } else
        for (std::string file; words >> file;) {
          // A file that is there, as only one saved moves between editors.
          Files::save(file, "");
          _editors.at(first).open((std::filesystem::current_path() / file).string());
        }
    }
    return true;
  }

  // The part anew, as a swap or a start makes it, then frames until it rests.
  void swap() {
    _part.emplace();
    _part->bind.node_name = _docking;
    _part->bind.view_named = "ide";
    _part->bind.registers = [this](std::string_view usage, std::string_view help) {
      return _registered.emplace_back(_commands.add(
          usage, help, _part->handler(), Primitive::no, std::nullopt, true));
    };
    _part->template port<VP_VIEW::Rect>("area") = _room;
    _part->template port<VP_VIEW::Metrics>("font").font.cell = {10, 20};
    _part->cook.lookup = &_views;
    _part->cook.command_port = &_commands;
    _part->cook.input_port = &_input;
    _part->cook.file_port = &_part->files;
    _views.changed = true;
    settle();
  }

  // Frames until one changes no view, sends no line and moves no focus, at most ten.
  void settle() {
    for (std::size_t frames = 0; frames < 10; ++frames) {
      _commands.frame();
      take_sent();
      if (std::exchange(_views.changed, false))
        bind();
      const std::size_t before = _sent.size();
      const std::string focus = std::exchange(_focused, std::string());
      if (!focus.empty())
        _part->template port<VP_VIEW::Typed>("typed").focus = focus;
      ++_part->cook.frame;
      _part->cooked();
      _input.given.clear(); // the frame's alone
      _commands.frame();
      take_sent();
      hold_kinds();
      if (!_views.changed && _sent.size() == before && focus.empty() && _focused.empty())
        return;
    }
    _sent.emplace_back("(and rests not in ten frames)");
  }

  void bind() {
    for (const Command command : std::exchange(_registered, {}))
      _commands.remove(command);
    FakeBind &bind = _part->bind;
    bind.in_view = *_views.unfolded("ide");
    bind.params.clear();
    const auto docking =
        std::ranges::find(bind.in_view.nodes, bind.node_name, &Node::name);
    for (const Param &param : docking->params)
      bind.params.emplace_back(param.key, param.value);
    follow(_editors, "editors", "text", [](PlayedEditor &editor, const Node &node) {
      if (const Param *const file = node.param("file");
          file && std::exchange(editor.opened, file->value) != file->value)
        editor.open(file->value);
    });
    follow(_graphs, "graphs", "graph", [](PlayedGraph &, const Node &) {});
    follow(_terminals,
           "terminals",
           "command-line",
           [&](PlayedTerminal &terminal, const Node &node) {
             const Connection *const place =
                 ::connection_into(bind.in_view, node.name, "place");
             terminal.paired = place ? place->from.node : std::string();
             terminal.typed_in = std::filesystem::current_path() / node.name;
             const std::string chats(terminal.chats_in(bind.in_view));
             const auto graph =
                 std::ranges::find(bind.in_view.nodes, terminal.paired, &Node::name);
             const Param *const linked =
                 graph == bind.in_view.nodes.end() ? nullptr : graph->param("linked");
             terminal.goes_with = linked && linked->value == ::tab_key(node.name);
             if (std::format(",{},", chats).find(std::format(",{},", terminal.front)) ==
                 std::string::npos)
               terminal.front = 0;
           });
    _part->bound();
  }

  // The members of one of the docking's chains, as the view has them now, each kept
  // while its node stays; as their parts hand them on.
  template <class Played, class Each>
  void follow(std::map<std::string, Played> &played,
              std::string_view port,
              std::string_view kind,
              Each each) {
    const View &view = _part->bind.in_view;
    std::vector<std::string> chain;
    if (const Connection *const last =
            ::connection_into(view, _part->bind.node_name, port))
      chain = ::chain_to(view, last->from.node);
    std::erase_if(played, [&](const auto &one) {
      return std::ranges::find(chain, one.first) == chain.end();
    });
    auto &handed = _part->template port<std::vector<typename Played::Handed *>>(port);
    handed.clear();
    for (const std::string &name : chain) {
      const auto node = std::ranges::find(view.nodes, name, &Node::name);
      if (node == view.nodes.end())
        throw std::logic_error("the chain names no node: " + name);
      Played &member = played[name];
      member.node = name;
      const Param *const shows = node->param("kind");
      member.shows_as = shows ? shows->value : std::string(kind);
      const Param *const project = node->param("project");
      member.desk = project ? std::optional(project->value) : std::nullopt;
      each(member, *node);
      handed.push_back(&member);
    }
  }

  // The kinds the docking's panels param names, laid as the desks part lays them: one it
  // names no longer goes with the nodes its file adds, each chain closing over them; one
  // named again comes back by its file's lines, with those of the other files that join
  // its nodes. What this sends is the desks part's, so no row says it.
  void hold_kinds() {
    const View &now = *_views.find("ide");
    const auto node = std::ranges::find(now.nodes, desk_docking, &Node::name);
    const Param *panels = node == now.nodes.end() ? nullptr : node->param("panels");
    if (!panels && node != now.nodes.end())
      panels = node->param("kinds");
    if (!panels)
      return;
    const std::string held = std::format(",{},", panels->value);
    if (std::exchange(_held_kinds, held) == held)
      return;
    std::vector<std::string> going, coming;
    for (const Kind &kind : _kinds) {
      if (&kind == &_kinds.front())
        continue; // the docks, of every kind
      const bool holds = held.find(std::format(",{},", kind.name)) != std::string::npos;
      for (const std::string &line : kind.lines)
        if (const std::vector<std::string_view> words = words_in(line);
            words[0] == "node" && words[1] == "add" && has(now, words[2]) != holds)
          (holds ? coming : going).emplace_back(words[2]);
    }
    if (!going.empty()) {
      std::vector<std::string> closing;
      for (const std::string_view port : {"graphs", "editors", "terminals"})
        if (const Connection *const last = ::connection_into(now, desk_docking, port))
          for (std::string &line : ::chain_closing(now,
                                                   ::chain_to(now, last->from.node),
                                                   port,
                                                   going,
                                                   [](std::string_view) { return true; }))
            closing.push_back(std::move(line));
      for (const std::string &name : going)
        lay(std::format("node remove keep {}", name));
      for (const std::string &line : closing)
        lay(line);
    }
    if (coming.empty())
      return;
    const auto comes = [&](std::string_view name) {
      return std::ranges::any_of(
          coming, [&](const std::string &each) { return within(name, each); });
    };
    for (const Kind &kind : _kinds)
      for (const std::string &line : kind.lines) {
        const std::vector<std::string_view> words = words_in(line);
        if (words[0] != "connect") {
          if (comes(words[2]))
            lay(line);
          continue;
        }
        const auto holds = [&](const Connection &each) {
          return each.name != words[1] && each.from.text() == words[2];
        };
        if (words.back().ends_with("-panel.bar.area") &&
            std::ranges::any_of(_views.find("ide")->connections, holds))
          continue; // another panel took its place while it was gone
        std::string part = std::format("connect {} {}", words[1], words[2]);
        const std::size_t bare = part.size();
        const View &then = *_views.find("ide");
        for (const std::string_view to : std::span(words).subspan(3))
          if ((comes(port_node(words[2])) || comes(port_node(to))) &&
              seated(then, port_node(words[2])) && seated(then, port_node(to)))
            part.append(1, ' ').append(to);
        if (part.size() > bare)
          lay(part);
      }
  }
  static bool has(const View &view, std::string_view name) {
    return std::ranges::find(view.nodes, name, &Node::name) != view.nodes.end();
  }
  // Whether the view holds the node, or one it is inside.
  static bool seated(const View &view, std::string_view name) {
    return std::ranges::any_of(view.nodes,
                               [&](const Node &each) { return within(name, each.name); });
  }
  void lay(const std::string &line) {
    _commands.frame();
    take_sent();
    try {
      _commands.send("ide: " + line);
    } catch (const std::exception &refused) {
      _sent.push_back(
          std::format("(the desks part's {} refused: {})", line, refused.what()));
    }
    _commands.frame(); // which no row says
  }

  void take_sent() {
    constexpr std::string_view mark = "command: ";
    for (const Logged &each : _commands.log())
      if (const std::size_t at = each.text.find(mark); at != std::string::npos)
        _sent.push_back(each.text.substr(at + mark.size()));
  }

  std::string said() const {
    std::string text;
    for (const std::string &line : _sent)
      text.append(text.empty() ? "" : " | ")
          .append(shortened(unwired(line.starts_with("ide: ") ? line.substr(5) : line)));
    return text;
  }

  // A connect line with ... for the readers its connection had as the step began, all of
  // them and first, as one of the desk's palette has some fifty; whole when any moved.
  std::string unwired(const std::string &line) const {
    const std::vector<std::string_view> words = words_in(line);
    if (words.size() < 4 || words[0] != "connect")
      return line;
    const auto was = std::ranges::find(_wired, words[1], &Connection::name);
    if (was == _wired.end() || was->from.text() != words[2])
      return line;
    const std::span<const std::string_view> readers = std::span(words).subspan(3);
    if (was->to.size() < 2 || readers.size() < was->to.size() ||
        !std::ranges::equal(
            readers.first(was->to.size()), was->to, {}, {}, &Endpoint::text))
      return line;
    std::string text = std::format("connect {} {} ...", words[1], words[2]);
    for (const std::string_view reader : readers.subspan(was->to.size()))
      text.append(1, ' ').append(reader);
    return text;
  }

  std::string layout() {
    std::string text;
    for (const VP_VIEW::Seated &each :
         _part->template port<VP_VIEW::Seats>("seats").seated) {
      const std::string panel = shortened(each.panel);
      text.append(text.empty() ? "" : ", ")
          .append(panel.starts_with("~.") ? panel.substr(2) : panel);
      if (each.area.extent.x == 0 || each.area.extent.y == 0)
        text += " hidden";
      else
        text += std::format(" {},{} {}x{}",
                            each.area.offset.x,
                            each.area.offset.y,
                            each.area.extent.x,
                            each.area.extent.y);
    }
    return text;
  }

  std::string _docking;
  VP_VIEW::Rect _room{.offset = {0, 20}, .extent = {1280, 700}};
  std::vector<Kind> _kinds;
  Log _log{Level::debug, "bench"};
  SandboxFiles _files;
  NoProcesses _processes;
  DeskViews _views;
  Commands _commands;
  std::optional<Edits> _edits;
  FakeInput _input;
  Command _focus, _close, _open, _tab, _ai, _type, _unlink;
  std::vector<Command> _registered;
  std::map<std::string, PlayedEditor> _editors;
  std::map<std::string, PlayedGraph> _graphs;
  std::map<std::string, PlayedTerminal> _terminals;
  std::optional<Running<Docking>> _part;
  std::string _held_kinds; // those the desk holds, joined and ended by commas
  std::string _focused; // the node a line gave the keys, which take them the next frame
  std::size_t _untitled = 0;
  std::vector<std::string> _sent;
  std::vector<Connection> _wired; // the view's, as the step began
};

} // namespace VP::bench
