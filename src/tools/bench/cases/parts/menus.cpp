#include "menus/Menus.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <array>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's ide/menus: menu.ini read a line a command, each under the kind of thing
// pressed; menu <kind> for <names> opens that kind's lines a word a column, where the
// pointer was, and the sections after it muted; a point opens the words after a word, and
// a press hands the line it ends to the terminal's type, run, or begun up to the word it
// wants; escape, or a press anywhere but on a word, shuts it and gives the focus back.
// A step is a line or a frame; its rows are numbered, as the record sorts its rows, and
// each step's name starts with its number, so the rows read in the order they ran.

namespace VP::bench {

namespace {

using Params = std::vector<std::pair<std::string, std::string>>;

// The menu command, the one bind registers.
constexpr std::uint32_t menu_command = 0;

// What the ide's commands port lists: each a line of menu.ini sends, and the menus' own.
std::vector<std::string> ide_usages() {
  return {"new <file>",
          "recipe drop <recipe> [<name>]",
          "recipe make <node> <name>",
          "recipe sync <node>",
          "cd [<folder>]",
          "view new [<name>]",
          "view load <project>",
          "view save",
          "view save as [<name>]",
          "view switch <view>",
          "view close [<view>]",
          "view close force [<view>]",
          "view remove <project>",
          "view list",
          "view show [<image>]",
          "view rename <name>",
          "connect <name> <from> <to>",
          "connect declare <writer> <file> <name>",
          "disconnect <name>",
          "param set <node> <key> <value>",
          "param declare <file> <type> <name>",
          "open <file>",
          "probe stats [<node>]",
          "info [<node>]",
          "rename <from> <to>",
          "copy [<from> <to>]",
          "remove <path>",
          "remove force <path>",
          "node move <node> <under>",
          "node add <node>",
          "close left <file>",
          "close right <file>",
          "close all <file>",
          "mode edit",
          "mode perform",
          "mode toggle",
          "zoom in",
          "zoom out",
          "zoom reset",
          "help [<command>]",
          "type <line>",
          "complete <line>",
          "focus [<node>]",
          "panel show <panel>",
          "graph show <path>",
          "tree show <path>",
          "menu [<value>...]"};
}

// The room the graph's find bar leaves and the graph's place, as the ide connects them
// to the menus.
std::vector<Connection> connected() {
  return {{.name = "area",
           .from = {.node = "bar", .port = "rest"},
           .to = {{.node = "ide.menu.menus", .port = "area"}}},
          {.name = "place",
           .from = {.node = "graph", .port = "place"},
           .to = {{.node = "ide.menu.menus", .port = "place"}}}};
}

// A project: a node a with a compute shader, its C++, notes, a hidden file and a folder;
// a node inside a, a shader its only file, which has no ports yet, as before its first
// build; a node b with a lone vertex shader; a node c that uses a recipe; a node d with a
// shader of two pass block fields and C++ that takes one; a view it hosts; a folder no
// node names, a shader in it; and the ide's menu.ini.
std::filesystem::path tree(const Rows &rows) {
  const std::filesystem::path place = planted(
      rows,
      {"proj/view.vlp=[manifest]\nversion = 1\n",
       "proj/a/A.comp=void main() {}\n",
       "proj/a/A.cpp=int a;\n",
       "proj/a/notes.txt=notes\n",
       "proj/a/.hidden=x\n",
       "proj/a/sub",
       "proj/a/inner/I.comp=void main() {}\n",
       "proj/b/B.vert=void main() {}\n",
       "proj/d/D.comp=layout(set = 1, binding = 0) uniform Pass { float speed; float "
       "gain; };\nvoid main() {}\n",
       "proj/d/D.cpp=const float speed = node.value<float>(\"speed\");\n",
       "proj/shown/view.vlp=[manifest]\nversion = 1\n",
       "proj/stray/S.txt=s\n",
       "proj/stray/S.comp=void main() {}\n"});
  Files::save(place / "menus" / "menu.ini",
              Files::text(rows.repo() / "src" / "runtime" / "recipes" / "vulpen" / "ide" /
                          "menu.ini"));
  return place;
}

View project(const std::filesystem::path &proj) {
  View view{.name = "proj", .file = proj / "view.vlp"};
  view.children = {{.name = "shown", .file = proj / "shown" / "view.vlp"}};
  view.nodes = {{.name = "root"},
                {.name = "a", .files = {"A.comp", "A.cpp", "notes.txt"}},
                {.name = "a.inner", .files = {"I.comp"}},
                {.name = "b", .files = {"B.vert"}},
                {.name = "c", .recipe = "parts/bar"},
                {.name = "d", .files = {"D.comp", "D.cpp"}},
                {.name = "b.sub"}};
  view.connections = {{.name = "out", .from = {"a", "out"}, .to = {{"b", "in"}}}};
  return view;
}

// Its nodes' ports as their binds found them: a's buffer out joined to b's in, a's loose
// buffer, alike to b's and d's loose ones, its speed, a value a param sets, a picture it
// draws and an object its C++ writes; b's buffer of no type named; b.sub's loose buffer,
// alike to d's; a.inner none yet.
std::vector<NodePort> ports() {
  return {
      {.node = "a",
       .name = "out",
       .kind = "buffer",
       .writes = true,
       .holds = "Particle",
       .joined = true},
      {.node = "a",
       .name = "loose",
       .kind = "buffer",
       .writes = true,
       .holds = "Particle",
       .alike = {"b.in2", "d.in"}},
      {.node = "a", .name = "speed", .kind = "value", .holds = "float"},
      {.node = "a",
       .name = "picture",
       .kind = "image",
       .writes = true,
       .holds = "R8G8B8A8_UNORM",
       .joined = true},
      {.node = "b", .name = "in", .kind = "buffer", .holds = "Particle", .joined = true},
      {.node = "b",
       .name = "in2",
       .kind = "buffer",
       .holds = "Particle",
       .alike = {"a.loose"}},
      {.node = "d",
       .name = "in",
       .kind = "buffer",
       .holds = "Particle",
       .alike = {"a.loose"}},
      {.node = "a", .name = "state", .kind = "object", .writes = true, .holds = "State"},
      {.node = "b", .name = "raw", .kind = "buffer", .writes = true, .joined = true},
      {.node = "b.sub",
       .name = "loose",
       .kind = "buffer",
       .writes = true,
       .holds = "Particle",
       .alike = {"d.in"}}};
}

Event pointer_at(float x, float y) {
  return {.kind = Event::Kind::pointer, .at = {x, y}};
}
Event pressed_down() {
  return {.kind = Event::Kind::button, .down = true, .name = "left"};
}
Event key_down(std::string name) {
  return {.kind = Event::Kind::key, .down = true, .name = std::move(name)};
}

// A word a column shows: its label and the line its press sends, lit on the path chosen,
// muted, and the line the pointer coming onto it sends; | for the rule.
std::string item_text(const VP_VIEW::Item &item) {
  if (item.label.empty() && item.command.empty())
    return "|";
  std::string text = std::format("{} > {}", VP::bench::slashed(item.label), item.command);
  if (item.current)
    text += ", lit";
  if (item.role)
    text += ", " + std::string(VP_VIEW::role_names.at(*item.role));
  if (!item.hover.empty())
    text += ", hover " + item.hover;
  return text;
}

// The rows of a step, numbered; none answered says so.
void told(Rows &rows, std::string_view what, std::vector<std::string> lines) {
  if (lines.empty())
    lines.emplace_back("nothing");
  for (std::size_t at = 0; at < lines.size(); ++at)
    rows.row(std::format("{} {:02}: {}", what, at + 1, lines[at]));
}

struct Framed {
  Running<Menus> node;
  FakeCommands commands;
  FakeInput input;
  std::filesystem::path place;
  std::filesystem::path proj;
  // How many recipes and nodes the terminal completes, past the three recipes it has.
  int recipes_listed = 3;
  int nodes_listed = 17;

  explicit Framed(const Rows &rows,
                  Params params = {{"line", "ide.terminal.line"},
                                   {"shows", "ide.terminal"}},
                  bool joined = true)
      : node(std::move(params)), place(tree(rows)), proj(place / "proj") {
    node.bind.node_name = "ide.menu.menus";
    node.bind.view_named = "ide";
    if (joined)
      node.bind.in_view.connections = connected();
    node.bound();
    node.files.node_files = {(place / "menus" / "menu.ini").string()};
    node.cook.file_port = &node.files;
    node.cook.command_port = &commands;
    node.cook.input_port = &input;
    node.cook.views = {{"proj", project(proj)}};
    node.cook.views["shown"] = View{.name = "shown", .file = proj / "shown" / "view.vlp"};
    node.cook.view_ports = {{"proj", ports()}};
    node.port<VP_VIEW::Rect>("area") = {.offset = {5, 6}, .extent = {300, 200}};
    node.port<VP_VIEW::Place>("place").folder = proj.string();
    node.port<VP_VIEW::Typed>("typed").focus = "ide.graph";
    commands.listed = ide_usages();
    commands.now = "proj";
    // What the terminal completes, as Tab lists it, at a view's address or none: recipes,
    // one a folder; views; and more nodes than a column lists.
    commands.answers = [this](std::string_view line) -> std::string {
      if (line.starts_with("proj: "))
        line.remove_prefix(std::string_view("proj: ").size());
      std::string many;
      if (line == "complete recipe drop \"\"") {
        many = "parts/bar\nparts/join\ncomponents/\n<recipe>\n";
        for (int at = 4; at <= recipes_listed; ++at)
          many += std::format("r{}\n", at);
      } else if (line == "complete view switch \"\"" ||
                 line == "complete view close \"\"") {
        many = "proj\nshown";
      } else if (line == "complete node move \"\"") {
        for (int at = 1; at <= nodes_listed; ++at)
          many += std::format("n{}\n", at);
      } else if (!line.starts_with("complete")) {
        many = "done";
      }
      return many;
    };
  }
  // A path as a person reads it, from where vulpen started, which the cwd context moves,
  // or whole: <here> for the row's folder either way.
  std::string seen(std::string text) const {
    const std::string from_start =
        place.lexically_proximate(std::filesystem::current_path()).generic_string();
    for (std::size_t at = text.find(from_start);
         !from_start.empty() && at != std::string::npos;
         at = text.find(from_start, at))
      text.replace(at, from_start.size(), "<here>");
    return VP::bench::here(text, place);
  }
  // A menu line, <proj> in its words the project's folder: what it sent, then what it
  // answered or refused.
  void menu(Rows &rows, std::string_view what, std::vector<std::string> words) {
    for (std::string &word : words)
      if (word.starts_with("<proj>"))
        word = proj.string() + word.substr(std::string_view("<proj>").size());
    FakeCall call;
    call.running = {menu_command};
    call.words = std::move(words);
    call.views = node.cook.views;
    call.command_port = &commands;
    call.file_port = &node.files;
    commands.sent.clear();
    std::vector<std::string> lines;
    try {
      node.called(call);
      for (const std::string &reply : call.replies)
        lines.push_back("answered " + escaped(reply));
    } catch (...) {
      lines.push_back(thrown());
    }
    if (!commands.sent.empty())
      lines.insert(lines.begin(), "sent " + show(commands.sent, rows.names()));
    for (std::string &line : lines)
      line = seen(std::move(line));
    told(rows, what, std::move(lines));
  }
  // A frame of these events, and the keys typed to the node in focus: what it sent, each
  // column's words, where the menus show and whether they hold the pointer.
  void frame(Rows &rows,
             std::string_view what,
             std::vector<Event> events = {},
             std::vector<Event> typed = {}) {
    input.given = std::move(events);
    node.port<VP_VIEW::Typed>("typed").events = std::move(typed);
    commands.sent.clear();
    node.cook.held = 0;
    std::vector<std::string> lines;
    try {
      node.cooked();
    } catch (...) {
      lines.push_back(thrown());
    }
    if (!commands.sent.empty())
      lines.push_back("sent " + show(commands.sent, rows.names()));
    for (const std::string_view column : {"first", "second", "third"})
      for (const VP_VIEW::Item &item : node.port<VP_VIEW::Items>(column))
        lines.push_back(std::format("{} {}", column, item_text(item)));
    lines.push_back(std::format("at {}, held {}",
                                show(node.port<VP_VIEW::Rect>("at"), rows.names()),
                                node.cook.held));
    for (std::string &line : lines)
      line = seen(std::move(line));
    told(rows, what, std::move(lines));
  }
  // menu <section> for <names>, then the frame after it, the pointer there.
  void opened(Rows &rows, std::string_view what, std::vector<std::string> words) {
    menu(rows, std::format("{} 1 line", what), std::move(words));
    frame(rows, std::format("{} 2 frame", what), {pointer_at(40, 50)});
  }
};

} // namespace

void cases(Bench &bench) {
  // Its command, with its usage and help (RV04), its params, its file and its ports:
  // the area and the place only where connected.
  bench.check("Menus.cpp/Menus::bind", [](Rows &rows) {
    for (const bool joined : {false, true})
      for (const Params &params : {Params{{"line", "t.line"}, {"shows", "t"}},
                                   Params{{"line", "t.line"}},
                                   Params{}}) {
        Running<Menus> node(params);
        node.bind.node_name = "ide.menu.menus";
        if (joined)
          node.bind.in_view.connections = connected();
        std::vector<std::string> lines;
        try {
          node.bound();
          lines = node.bind.asked;
        } catch (...) {
          lines.push_back(thrown());
        }
        told(rows,
             std::format("{} params{}",
                         params.size(),
                         joined ? ", area and place connected" : ""),
             std::move(lines));
      }
  });

  bench.check("Lines.h/words_of", [](Rows &rows) {
    for (const std::string_view text : {"", "a", "  a  b\t\nc\r\n", " \t\r\n"})
      rows.row(
          std::format("{} -> {}", escaped(text), show(::words_of(text), rows.names())));
  });

  // A word of only marks, which a column never shows.
  bench.check("Lines.h/only_marks", [](Rows &rows) {
    for (const std::string_view word : {"{}",
                                        "{/}",
                                        "{}:",
                                        "{/}/<path>",
                                        "{1}{2}",
                                        "x{}",
                                        "{image}",
                                        "{nope}",
                                        "",
                                        "{{}}"})
      rows.row(std::format("{} -> {}", escaped(word), only_marks(std::string(word))));
  });

  // A line's columns, the placeholder a column lists, and what the line asks: refused
  // where it sends no line, or takes more columns than the menu has; whether a command
  // takes it is asked as it is pressed.
  bench.check("Lines.h/line_of", [](Rows &rows) {
    for (const std::string_view text : {"connect <link>",
                                        "param set {} <key> <value>",
                                        "new {/}/<start>",
                                        "new {/}/<name>",
                                        "{}: view save as <name>",
                                        "node move {1} {2}",
                                        "node move {} <node>",
                                        "view show {image}",
                                        "recipe drop <recipe> <name>",
                                        "open {/}/<path",
                                        "cd ..",
                                        "copy",
                                        "help",
                                        "nothing here",
                                        "{}:",
                                        "view save as now <recipe>",
                                        "zoom in <link>",
                                        "copy {} <file>"}) {
      try {
        const ::Line line = line_of(text, "s");
        rows.row(std::format(
            "{} -> columns {}, first {}, listed {} {}{}{}{}{}{}",
            text,
            show(std::vector<std::string>(line.columns().begin(), line.columns().end()),
                 rows.names()),
            line.first,
            line.listed,
            line.kind.empty() ? "none" : line.kind,
            line.prefix.empty() ? "" : " after " + line.prefix,
            line.joins() ? ", joins" : "",
            line.wants() ? ", wants a word" : "",
            line.names_subject() ? ", names what was pressed" : "",
            line.names_image() ? ", names an image" : ""));
      } catch (...) {
        rows.row(std::format("{} -> {}", text, thrown()));
      }
    }
  });

  // Each line under its section, in order; refused, naming the line, for a line before
  // a section, a section no name or one the command takes itself, and a line twice.
  bench.check("Lines.h/lines_of", [](Rows &rows) {
    const std::string shipped = Files::text(rows.repo() / "src" / "runtime" / "recipes" /
                                            "vulpen" / "ide" / "menu.ini");
    std::vector<std::string> sections;
    for (const ::Line &line : lines_of(shipped))
      if (sections.empty() || !sections.back().starts_with(line.section + " "))
        sections.push_back(line.section + " 1");
      else
        sections.back() =
            std::format("{} {}",
                        line.section,
                        std::stoi(sections.back().substr(line.section.size())) + 1);
    rows.row("the ide's menu.ini -> " + show(sections, rows.names()));
    for (const std::string_view text : {"cd ..\n",
                                        "[]\ncd ..\n",
                                        "[point]\ncd ..\n",
                                        "[node\ncd ..\n",
                                        "[a]\ncd ..\n# c\n\ncd ..\n",
                                        "[a]\ncd ..\n[b]\ncd ..\n",
                                        "[a]\ncd .. # back\nnope {}\n"}) {
      try {
        std::vector<std::string> read;
        for (const ::Line &line : lines_of(text))
          read.push_back(
              std::format("[{}] {}", line.section, VP::joined(line.words, " ")));
        rows.row(std::format("{} -> {}", escaped(text), show(read, rows.names())));
      } catch (...) {
        rows.row(std::format("{} -> {}", escaped(text), thrown()));
      }
    }
  });

  // menu with no words shuts the menus; with sections it opens them, for names too;
  // refused for a section menu.ini lacks, for with no names or no sections, and a point
  // or a press while none shows.
  bench.check("Menus.cpp/Menus::command", [](Rows &rows) {
    Framed frame(rows);
    frame.menu(rows, "01 menu", {});
    frame.menu(rows, "02 menu ground project", {"ground", "project"});
    frame.menu(rows, "03 menu node for a d", {"node", "for", "a", "d"});
    frame.menu(rows, "04 menu nope", {"nope"});
    frame.menu(rows, "05 menu for a", {"for", "a"});
    frame.menu(rows, "06 menu node for", {"node", "for"});
    Framed shut(rows);
    shut.menu(rows, "07 menu point node info, none showing", {"point", "node", "info"});
    shut.menu(rows, "08 menu press node, too few words", {"press", "node"});
    shut.menu(rows, "09 menu press node info, none showing", {"press", "node", "info"});
    // menu alone while menus show: they shut the frame after, the focus given back.
    Framed shown(rows);
    shown.opened(rows, "10 menu node for a", {"node", "for", "a"});
    shown.menu(rows, "11 menu", {});
    shown.frame(rows, "12 the frame after");
  });

  // A node's menu: opened where the pointer is, the focus taken, the pointer held; each
  // word a point opens shows the words after it; a press on a word that ends a line hands
  // it on, or begins it, showing the terminal's panel and giving it the focus; the menus
  // shut the frame after, giving the focus back unless a line was begun.
  bench.check("Menus.cpp/Menus::open", [](Rows &rows) {
    Framed frame(rows);
    frame.opened(rows, "01 menu node for a", {"node", "for", "a"});
    frame.menu(rows, "02 point at connect", {"point", "node", "connect"});
    frame.frame(rows, "03 the frame after");
    frame.menu(rows, "04 point at connect loose", {"point", "node", "connect", "loose"});
    frame.frame(rows, "05 the frame after");
    frame.menu(rows, "06 point at param set", {"point", "node", "param", "set"});
    frame.frame(rows, "07 the frame after");
    frame.menu(rows, "08 point at open", {"point", "node", "open"});
    frame.frame(rows, "09 the frame after");
    frame.menu(rows, "10 point at new", {"point", "node", "new"});
    frame.frame(rows, "11 the frame after");
    frame.menu(rows, "12 press new, begun", {"press", "node", "new"});
    frame.frame(rows, "13 the frame after, a line begun: the focus kept");
    frame.frame(rows, "14 the frame after that");
  });

  // A press: a line whole run, a value a column listed, a link's two words; a word no
  // column listed refused, naming those listed; a word that ends no line opens the words
  // after it and keeps the menus.
  bench.check("Menus.cpp/Menus::press", [](Rows &rows) {
    const auto pressing = [&](std::string_view what,
                              std::vector<std::string> opening,
                              std::vector<std::string> words) {
      Framed frame(rows);
      frame.opened(rows, std::format("{} 1", what), std::move(opening));
      frame.menu(rows, std::format("{} 2 press", what), std::move(words));
      frame.frame(rows, std::format("{} 3 the frame after", what));
    };
    pressing("01 info", {"node", "for", "a"}, {"press", "node", "info"});
    pressing("02 open A.comp", {"node", "for", "a"}, {"press", "node", "open", "A.comp"});
    pressing("03 open gone.txt, no file listed",
             {"node", "for", "a"},
             {"press", "node", "open", "gone.txt"});
    pressing("04 connect loose d.in",
             {"node", "for", "a"},
             {"press", "node", "connect", "loose", "d.in"});
    pressing("05 param set speed, a value wanted",
             {"node", "for", "a"},
             {"press", "node", "param", "set", "speed"});
    pressing(
        "06 param, which ends no line", {"node", "for", "a"}, {"press", "node", "param"});
    pressing("07 view show on a's picture",
             {"port", "for", "a.picture"},
             {"press", "port", "view", "show"});
    pressing("08 connect b.in2 on a's loose port",
             {"port", "for", "a.loose"},
             {"press", "port", "connect", "b.in2"});
    pressing("09 view save of the view shown",
             {"view", "for", "shown"},
             {"press", "view", "view", "save"});
    pressing("10 view close of the manifest",
             {"manifest", "for", "<proj>/view.vlp"},
             {"press", "manifest", "view", "close"});
    pressing("11 recipe drop components/, a folder",
             {"ground", "project", "for", "<proj>"},
             {"press", "ground", "recipe", "drop", "components/"});
    pressing("12 view switch shown",
             {"ground", "project", "for", "<proj>"},
             {"press", "ground", "view", "switch", "shown"});
    pressing("13 zoom in, muted",
             {"ground", "project", "for", "<proj>"},
             {"press", "project", "zoom", "in"});
    pressing("14 new beside a file, begun in its folder",
             {"file", "for", "<proj>/a/A.comp"},
             {"press", "file", "new"});
    pressing("15 info of a folder no node names",
             {"stray", "for", "stray"},
             {"press", "stray", "info"});
    // With the graph showing nothing, a path counts from where vulpen started.
    Framed nowhere(rows);
    nowhere.node.port<VP_VIEW::Place>("place").folder.clear();
    nowhere.opened(
        rows, "16 open A.comp, the graph showing nothing 1", {"node", "for", "a"});
    nowhere.menu(rows,
                 "16 open A.comp, the graph showing nothing 2 press",
                 {"press", "node", "open", "A.comp"});
    // A host that names no panel holding the line: the focus alone.
    Framed unpanelled(rows, {{"line", "ide.terminal.line"}});
    unpanelled.opened(rows, "17 new, begun, no panel named 1", {"node", "for", "a"});
    unpanelled.menu(
        rows, "17 new, begun, no panel named 2 press", {"press", "node", "new"});
    // A node that uses a recipe, which has no folder of its own yet: its folder by the
    // node's path all the same.
    pressing("18 new in c, which uses a recipe",
             {"node", "for", "c"},
             {"press", "node", "new"});
    // A port pressed: its node's folder.
    pressing("19 open A.comp on a's loose port",
             {"port", "for", "a.loose"},
             {"press", "port", "open", "A.comp"});
    // The files a conversation changed, its number before them: each alone in the menu
    // behind its counts, its press the line for that file, once; one it never listed.
    const std::filesystem::path folder = std::filesystem::current_path();
    const std::string changed = (folder / "a b.cpp").string();
    const std::string other = (folder / "there" / "b.h").string();
    const std::vector<std::string> listed{"changed",
                                          "for",
                                          "#3",
                                          std::format("\"+120 -4 {}\"", changed),
                                          std::format("\"  +3 -0 {}\"", other)};
    pressing("25 a file a conversation changed, a blank in its path",
             listed,
             {"press", "changed", std::format("\"{}\"", changed)});
    pressing("26 another", listed, {"press", "changed", other});
    pressing("27 one it did not change", listed, {"press", "changed", "/there/c.h"});
    // A word whose line lists what follows it ends no line: it opens the files.
    pressing("20 open, whose line lists the files",
             {"node", "for", "a"},
             {"press", "node", "open"});
    // Opened for nothing: a line naming what was pressed begun up to its mark.
    pressing(
        "21 new, opened for nothing", {"ground", "project"}, {"press", "ground", "new"});
    // No terminal registers type: a whole line runs as typed at the graph's folder, in
    // the current view; one begun is refused, as only a terminal finishes it; and with
    // the place unconnected, as typed where vulpen started.
    const auto untyped = [&](Framed &frame) {
      std::vector<std::string> usages = ide_usages();
      std::erase(usages, "type <line>");
      frame.commands.listed = usages;
    };
    Framed bare(rows);
    untyped(bare);
    bare.opened(rows, "22 info, no terminal 1", {"node", "for", "a"});
    bare.menu(rows, "22 info, no terminal 2 press", {"press", "node", "info"});
    Framed unfinished(rows);
    untyped(unfinished);
    unfinished.opened(rows, "23 new, begun, no terminal 1", {"node", "for", "a"});
    unfinished.menu(rows, "23 new, begun, no terminal 2 press", {"press", "node", "new"});
    Framed placeless(
        rows, {{"line", "ide.terminal.line"}, {"shows", "ide.terminal"}}, false);
    untyped(placeless);
    placeless.opened(rows, "24 info, no terminal, no place 1", {"node", "for", "a"});
    placeless.menu(
        rows, "24 info, no terminal, no place 2 press", {"press", "node", "info"});
  });

  // Left open as another desk shows, or as its own has no room for it, as perform mode
  // leaves it: it shuts by itself, giving the focus back to the graph it opened over, but
  // over another desk to none, as the keys are that desk's by then.
  bench.check("Menus.cpp/Menus::cook, left open", [](Rows &rows) {
    const auto left = [&](std::string_view what, const auto &leave) {
      Framed frame(rows);
      frame.node.bind.in_view.nodes = {{.name = "ide.graph"}};
      frame.node.cook.in_view = &frame.node.bind.in_view;
      frame.opened(rows, std::format("{} 1", what), {"node", "for", "a"});
      frame.node.port<VP_VIEW::Typed>("typed").focus = "ide.menu.menus";
      leave(frame);
      frame.frame(rows, std::format("{} 2 the frame it is left", what));
      frame.frame(rows, std::format("{} 3 the frame after", what));
    };
    left("1 the desk switched", [](Framed &frame) { frame.commands.now = "shown"; });
    left("2 no room, as in perform mode",
         [](Framed &frame) { frame.node.port<VP_VIEW::Rect>("area").extent.y = 0; });
  });

  // With several pressed: the lines joining them first, then a rule, then those run once
  // for each; a link labelled by its connection's name; node move from the first to the
  // second; past sixteen nodes the placeholder, whose press lists them.
  bench.check("Menus.cpp/Menus::links_of", [](Rows &rows) {
    Framed pair(rows);
    pair.opened(rows, "01 menu pair for a d", {"pair", "for", "a", "d"});
    pair.menu(rows, "02 press connect loose", {"press", "pair", "connect", "loose"});
    Framed moved(rows);
    moved.opened(rows, "03 menu pair for a d", {"pair", "for", "a", "d"});
    moved.menu(rows, "04 press node move", {"press", "pair", "node", "move"});
    Framed each(rows);
    each.opened(rows, "05 menu pair for a d", {"pair", "for", "a", "d"});
    each.menu(rows, "06 press info", {"press", "pair", "info"});
    Framed three(rows);
    three.opened(rows, "07 menu nodes for a b d", {"nodes", "for", "a", "b", "d"});
    three.menu(rows, "08 press connect loose", {"press", "nodes", "connect", "loose"});
    Framed many(rows);
    many.opened(rows, "09 menu nodes for a b d", {"nodes", "for", "a", "b", "d"});
    many.menu(rows, "10 point at node move", {"point", "nodes", "node", "move"});
    many.frame(rows, "11 the frame after");
    many.menu(
        rows, "12 press node move <node>", {"press", "nodes", "node", "move", "<node>"});
    // A connection named for the writer's port already: the node's name before it.
    Framed taken(rows);
    taken.node.cook.views["proj"].connections.push_back(
        {.name = "loose", .from = {"b", "out"}, .to = {{"d", "in3"}}});
    taken.opened(rows, "13 menu pair for a d, loose taken", {"pair", "for", "a", "d"});
    taken.menu(rows, "14 press connect a-loose", {"press", "pair", "connect", "a-loose"});
    // A writer inside another node, its port's name taken too: the last of its node's
    // path before it.
    Framed nested(rows);
    nested.node.cook.views["proj"].connections.push_back(
        {.name = "loose", .from = {"b", "out"}, .to = {{"d", "in3"}}});
    nested.opened(
        rows, "15 menu pair for b.sub d, loose taken", {"pair", "for", "b.sub", "d"});
    nested.menu(
        rows, "16 press connect sub-loose", {"press", "pair", "connect", "sub-loose"});
  });

  // What the menus find for a node pressed: its files, the draw stages they lack, the
  // values a param sets, the connections joining it; for a node inside another, as for
  // any other node, its own folder's.
  bench.check("Menus.cpp/Menus::found", [](Rows &rows) {
    const auto found_for = [&](std::string_view what, std::string named) {
      Framed frame(rows);
      frame.opened(rows, std::format("{} 1", what), {"node", "for", named});
      frame.menu(
          rows, std::format("{} 2 point at open", what), {"point", "node", "open"});
      frame.frame(rows, std::format("{} 3", what));
      frame.menu(rows, std::format("{} 4 point at new", what), {"point", "node", "new"});
      frame.frame(rows, std::format("{} 5", what));
      frame.menu(rows,
                 std::format("{} 6 press open on the first file listed", what),
                 {"press", "node", "open", "A.comp"});
    };
    found_for("01 b, a lone vertex shader", "b");
    found_for("02 a.inner, a node inside a, no ports yet", "a.inner");
    found_for("03 c, a node that uses a recipe", "c");
    Framed ground(rows);
    ground.opened(rows,
                  "04 the ground of the project, by its folder's path",
                  {"ground", "project", "for", "<proj>"});
    ground.menu(rows, "05 point at new", {"point", "ground", "new"});
    ground.frame(rows, "06 the frame after");
    Framed file(rows);
    file.opened(rows, "07 a's A.comp, by its path", {"file", "for", "<proj>/a/A.comp"});
    file.menu(rows, "08 point at param declare", {"point", "file", "param", "declare"});
    file.frame(rows, "09 the frame after");
  });

  // Escape typed to it shuts it, and a press anywhere the frame after the one it opened
  // in; the press another node opened it for shuts nothing.
  bench.check("Menus.cpp/Menus::follow", [](Rows &rows) {
    Framed frame(rows);
    frame.menu(rows, "01 menu node for a", {"node", "for", "a"});
    frame.frame(
        rows, "02 the frame it opens in, the press that opened it", {pressed_down()});
    frame.node.port<VP_VIEW::Typed>("typed").focus = "ide.menu.menus";
    frame.frame(rows, "03 escape typed to it", {}, {key_down("escape")});
    frame.frame(rows, "04 the frame after");
    // As the keys part takes the line focus ide.graph, the frame after.
    frame.node.port<VP_VIEW::Typed>("typed").focus = "ide.graph";
    frame.menu(rows, "05 menu node for a", {"node", "for", "a"});
    frame.frame(rows, "06 the frame it opens in");
    frame.frame(rows, "07 a press elsewhere", {pressed_down()});
    frame.frame(rows, "08 the frame after");
    frame.frame(rows, "09 a press with none shown", {pressed_down()});
    // Shut, and the focus theirs still, as a refused line leaves it: they give it back
    // once, and not again.
    frame.node.port<VP_VIEW::Typed>("typed").focus = "ide.menu.menus";
    frame.frame(rows, "10 shut, the focus theirs");
    frame.frame(rows, "11 the frame after");
  });

  // What the terminal completes for a word, as Tab lists it; none where nothing
  // completes, as headless.
  bench.check("Menus.cpp/Menus::completed", [](Rows &rows) {
    Framed frame(rows);
    frame.opened(rows, "01 the ground", {"ground", "for", "<proj>"});
    frame.menu(rows, "02 point at recipe drop", {"point", "ground", "recipe", "drop"});
    frame.frame(rows, "03 the frame after");
    Framed headless(rows);
    std::vector<std::string> usages = ide_usages();
    std::erase(usages, "complete <line>");
    headless.commands.listed = usages;
    headless.opened(
        rows, "04 the ground, nothing completing", {"ground", "for", "<proj>"});
    headless.menu(rows, "05 point at view switch", {"point", "ground", "view", "switch"});
    headless.frame(rows, "06 the frame after");
    // Lines going to the view vulpen started with, which no address names.
    Framed start(rows);
    start.commands.now = "";
    start.node.cook.views[""] = start.node.cook.views.at("proj");
    start.node.cook.view_ports[""] = ports();
    start.opened(rows, "07 the start view's ground", {"ground", "for", "<proj>"});
    start.menu(rows, "08 point at recipe drop", {"point", "ground", "recipe", "drop"});
    start.frame(rows, "09 the frame after");
    // Sixteen recipes, which a column lists whole; past sixteen, nothing pressed, the
    // placeholder, whose press lists them in the terminal through one line; two nodes
    // pressed past sixteen nodes, none, as the line runs for each.
    Framed sixteen(rows);
    sixteen.recipes_listed = 16;
    sixteen.opened(
        rows, "10 sixteen recipes, the ground for nothing", {"ground", "project"});
    sixteen.menu(rows, "11 point at recipe drop", {"point", "ground", "recipe", "drop"});
    sixteen.frame(rows, "12 the frame after");
    Framed seventeen(rows);
    seventeen.recipes_listed = 17;
    seventeen.opened(
        rows, "13 seventeen recipes, the ground for nothing", {"ground", "project"});
    seventeen.menu(
        rows, "14 point at recipe drop", {"point", "ground", "recipe", "drop"});
    seventeen.frame(rows, "15 the frame after");
    seventeen.menu(rows,
                   "16 press recipe drop <recipe>",
                   {"press", "ground", "recipe", "drop", "<recipe>"});
    Framed two(rows);
    two.opened(
        rows, "17 menu nodes for a d, seventeen nodes", {"nodes", "for", "a", "d"});
    two.menu(rows, "18 point at node move", {"point", "nodes", "node", "move"});
    two.frame(rows, "19 the frame after");
  });

  // menu press, a section, a line's words, for and names: that line run for each, with
  // no menu showing, as a key does; refused for a line that wants a word or lists one.
  bench.check("Menus.cpp/Menus::press_for", [](Rows &rows) {
    Framed frame(rows);
    frame.menu(
        rows,
        "01 menu press file remove for two files",
        {"press", "file", "remove", "for", "<proj>/a/notes.txt", "<proj>/a/A.cpp"});
    frame.menu(
        rows, "02 menu press node info for a", {"press", "node", "info", "for", "a"});
    frame.menu(rows,
               "03 menu press node param set for a, wanting words",
               {"press", "node", "param", "set", "for", "a"});
    frame.menu(rows, "04 menu press node for a", {"press", "node", "for", "a"});
    frame.menu(rows, "05 menu press node info for", {"press", "node", "info", "for"});
    frame.menu(
        rows, "06 menu press nope info for a", {"press", "nope", "info", "for", "a"});
  });

  // menu.ini read again as it changes, while the menus show too; a mistake in it is
  // logged once, naming the line, and the menus open as they were, whether a frame or a
  // line read it first; one there from the start stops the node.
  bench.check("Menus.cpp/Menus::read", [](Rows &rows) {
    Framed frame(rows);
    frame.opened(rows, "01 menu node for a", {"node", "for", "a"});
    Files::save(frame.place / "menus" / "menu.ini", "[node]\ninfo {}\nprobe stats {}\n");
    frame.frame(rows, "02 menu.ini of two lines, the frame after");
    Files::save(frame.place / "menus" / "menu.ini", "[node]\ninfo {}\nnope {}\n");
    frame.frame(rows, "03 menu.ini naming no command, the frame after");
    frame.menu(rows, "04 menu node for a, then", {"node", "for", "a"});
    Files::save(frame.place / "menus" / "menu.ini", "info {}\n[node]\nprobe stats {}\n");
    frame.frame(rows, "05 menu.ini with a line in no section, the frame after");
    frame.opened(rows, "06 menu node for a", {"node", "for", "a"});
    rows.row("logged " + show(std::exchange(frame.node.cook.said, {}), rows.names()));
    Files::save(frame.place / "menus" / "menu.ini", "probe {}\n");
    frame.opened(rows, "07 another, read by the line first", {"node", "for", "a"});
    rows.row("logged " + show(frame.node.cook.said, rows.names()));
    Framed broken(rows);
    Files::save(broken.place / "menus" / "menu.ini", "probe {}\n");
    broken.frame(rows, "08 a line in no section from the start");
  });

  // A rebuild while the menus show binds the node again, which writes the columns anew
  // from the ports as they are then; opened for nothing, only the lines that address
  // nothing; a section muted after the kind's, its lines whole, with several pressed;
  // two pressed in a node's section, the lines that want a word left out.
  bench.check("Menus.cpp/Menus::write", [](Rows &rows) {
    Framed rebuilt(rows);
    rebuilt.opened(rows, "01 menu node for a", {"node", "for", "a"});
    rebuilt.menu(rows, "02 point at connect", {"point", "node", "connect"});
    rebuilt.frame(rows, "03 the frame after");
    for (NodePort &port : rebuilt.node.cook.view_ports.at("proj"))
      if (port.node == "a" && port.name == "loose") {
        port.joined = true;
        port.alike.clear();
      }
    rebuilt.node.bound();
    rebuilt.node.files.node_files.assign(rebuilt.node.bind.files.size(),
                                         (rebuilt.place / "menus" / "menu.ini").string());
    rebuilt.frame(rows, "04 a.loose joined, the node bound again, the frame after");
    Framed nothing(rows);
    nothing.opened(rows, "05 menu ground project, for nothing", {"ground", "project"});
    Framed muted(rows);
    muted.opened(rows,
                 "06 menu nodes project for a b d",
                 {"nodes", "project", "for", "a", "b", "d"});
    Framed two(rows);
    two.opened(rows, "07 menu node for a d", {"node", "for", "a", "d"});
  });

  // What a file pressed may declare: a .cpp's fields of its node's shaders that nothing
  // fills, and the C++ outputs the view's other nodes write; a shader's images and typed
  // buffers they write; a shader no node holds, nothing.
  bench.check("Menus.cpp/Menus::declarable", [](Rows &rows) {
    const auto declaring =
        [&](std::string_view what, std::string file, std::vector<std::string> point) {
          Framed frame(rows);
          frame.opened(rows, std::format("{} 1", what), {"file", "for", std::move(file)});
          std::vector<std::string> words{"point", "file"};
          words.insert(words.end(), point.begin(), point.end());
          frame.menu(rows, std::format("{} 2 point", what), std::move(words));
          frame.frame(rows, std::format("{} 3", what));
        };
    declaring("01 D.cpp's fields", "<proj>/d/D.cpp", {"param", "declare"});
    declaring("02 D.cpp's writers", "<proj>/d/D.cpp", {"connect", "declare"});
    declaring("03 D.comp's writers", "<proj>/d/D.comp", {"connect", "declare"});
    declaring("04 a shader no node holds", "<proj>/stray/S.comp", {"connect", "declare"});
  });
}

} // namespace VP::bench
