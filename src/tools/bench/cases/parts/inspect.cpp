#include "inspect/Inspect.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <filesystem>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/inspect: ls lists the view as folders, or where the graph is, as cd
// answers it; info shows a node, a view it hosts, a node inside a recipe a node uses, a
// file or a folder by its path, or with no name what the graph has selected; probe stats
// prints what each node costs, as a tree, a node holding others counting theirs. An
// answer's lines are a row each, numbered, as the record sorts its rows.

namespace VP::bench {

namespace {

using Params = std::vector<std::pair<std::string, std::string>>;

// The commands in the order bind registers them, each its index.
enum Line : std::uint32_t { ls_line, info_line, stats_line };

// A project as a person keeps one: the top's shader beside its manifest; a node with a
// shader, notes, a picture and a node inside it; a node that uses a recipe as it is, and
// one dropped from a recipe; a view it hosts; and a folder no node names.
std::filesystem::path tree(const Rows &rows) {
  const std::filesystem::path place =
      planted(rows,
              {"proj/view.vlp=[manifest]\nversion = 1\n",
               "proj/Top.comp=// top\nvoid main() {}\n",
               "proj/a/A.comp=#version 450\n  // a pass\n\nvoid main() {\n}\n",
               "proj/a/notes.md=# Notes\n\ntext\n",
               "proj/a/b/B.cpp=// b\nint b;\n",
               "proj/d/D.frag=void main() {}\n",
               "proj/inner/view.vlp=[manifest]\nversion = 1\n",
               "proj/stray/S.comp=void main() {}\n",
               "empty"});
  Files::save(place / "proj" / "a" / "picture.png", std::string("P\0NG", 4));
  return place;
}

// What a call answered, a row a line, numbered: each reply, or what it refused, after
// the lines it sent; none answered says so.
void told(Rows &rows, std::string_view what, std::vector<std::string> lines) {
  if (lines.empty())
    lines.emplace_back("no answer");
  for (std::size_t at = 0; at < lines.size(); ++at)
    rows.row(std::format("{} {:02}: {}", what, at + 1, lines[at]));
}

struct Framed {
  Running<Inspect> node;
  FakeCommands commands;
  SandboxFiles files;
  std::filesystem::path place;
  std::filesystem::path proj;
  View view;     // the view lines address, as its manifest holds it
  View unfolded; // the same as it runs, each node with its folder
  std::map<std::string, View, std::less<>> views;

  explicit Framed(const Rows &rows, Params params = {})
      : node(std::move(params)), place(tree(rows)), proj(place / "proj") {
    node.bound();
    // No graph runs unless a case says so, as no node registers cd: ls lists the view.
    commands.listed = std::vector<std::string>{};
    view.name = "proj";
    view.file = proj / "view.vlp";
    view.children.push_back({.name = "inner", .file = proj / "inner" / "view.vlp"});
    view.nodes = {{.name = "root", .files = {"Top.comp"}},
                  {.name = "a",
                   .files = {"A.comp", "notes.md", "picture.png"},
                   .params = {{"speed", "2"}}},
                  {.name = "a.b", .files = {"B.cpp"}},
                  {.name = "c", .recipe = "parts/bar", .params = {{"x.color", "red"}}},
                  {.name = "d", .recipe = "bar@0a1b2c3d", .files = {"D.frag"}}};
    view.connections = {
        {.name = "out", .from = {"a", "out"}, .to = {{"a.b", "in"}}},
        {.name = "window", .from = {"inner", ""}, .to = {{"d", "under"}}}};
    unfolded = view;
    for (Node &each : unfolded.nodes)
      each.folder = each.name == "root" ? proj
                    : each.name == "c"  ? place / "library" / "bar"
                                        : proj / path_of(each.name);
    unfolded.nodes.push_back(
        {.name = "c.x", .files = {"X.comp"}, .folder = place / "library" / "bar" / "x"});
    views["proj"] = view;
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
  // A line of a command at the view, with its costs: its rows.
  void ran(Rows &rows,
           std::string_view what,
           Line line,
           std::vector<std::string> words = {},
           std::vector<Cost> costs = {}) {
    FakeCall call;
    call.running = {static_cast<std::uint32_t>(line)};
    call.words = std::move(words);
    call.addressed = view;
    call.unfolded_view = unfolded;
    call.views = views;
    call.addressed_costs = std::move(costs);
    call.command_port = &commands;
    call.file_port = &files;
    commands.sent.clear();
    std::vector<std::string> lines;
    try {
      node.called(call);
      for (const std::string &reply : call.replies)
        lines.push_back(escaped(seen(reply)));
    } catch (...) {
      lines.push_back(seen(thrown()));
    }
    if (!commands.sent.empty())
      lines.insert(lines.begin(), "sent " + show(commands.sent, rows.names()));
    told(rows, what, std::move(lines));
  }
};

// A view's costs as the schedule keeps them: a node, what it cooked and ran a frame.
Cost cost(std::string_view name, float cpu, float gpu = 0.0f, bool timed = true) {
  return {.node = name,
          .cpu = cpu,
          .gpu = gpu,
          .cooks = cpu > 0.0f,
          .runs = gpu > 0.0f || !timed,
          .timed = timed && gpu > 0.0f};
}

} // namespace

void cases(Bench &bench) {
  // Its commands, each with its usage and help (RV04); it reads no params.
  bench.check("Inspect.cpp/Inspect::bind", [](Rows &rows) {
    Running<Inspect> node;
    node.bound();
    told(rows, "no params", node.bind.asked);
  });

  // By a file's ending, what starts a comment in it; none where a file has none.
  bench.check("Inspect.cpp/comment_of", [](Rows &rows) {
    for (const std::string_view name : {"A.cpp",
                                        "A.h",
                                        "A.inl",
                                        "Sky.glsl",
                                        "Draw.frag",
                                        "Version.h.in",
                                        "view.vlp",
                                        "CMakeLists.txt",
                                        "export.cmake",
                                        "run.ps1",
                                        "menu.ini",
                                        "README.md",
                                        "A.CPP",
                                        "Makefile",
                                        ".ini",
                                        "a.tar.gz",
                                        "sub/dir/B.comp"})
      rows.row(std::format("{} -> {}", name, escaped(comment_of(name))));
  });

  // A text's lines as the statistics count them: code, comment, blank; one holding a zero
  // byte is no text.
  bench.check("Inspect.cpp/lines_of", [](Rows &rows) {
    const auto counted =
        [&](std::string_view what, std::string_view text, std::string_view comment) {
          const Lines lines = lines_of(text, comment);
          rows.row(std::format(
              "{} -> {}{}", what, said(lines), lines.text ? "" : ", no text"));
        };
    counted("empty", "", "//");
    counted("one line, no newline", "int a;", "//");
    counted("one line", "int a;\n", "//");
    counted("two blank lines", "\n\n", "//");
    counted("a comment indented, a tab's blank, a carriage return",
            "  // c\n x\n\t\n\r\n",
            "//");
    counted("a line of code ending in a comment", "x; // c\n", "//");
    counted("# in C++, a directive", "#include <a>\n", "//");
    counted("# in a manifest", "# c\n[node \"a\"]\n", "#");
    counted("no comment marker", "# Notes\n\ntext\n", "");
    counted("a zero byte", std::string_view("a\0b\n", 4), "//");
    counted("Windows line ends", "a\r\n\r\n// c\r\n", "//");
    counted(
        "a block comment of three lines, then code", "/* a\n * b\n */\nint a;\n", "//");
    counted("a // inside a string", "const char *s = \"// x\";\n", "//");
    counted("a form feed alone", "\f\n", "//");
  });

  // A column's time and bar: blanks where nothing runs, ? for a pass the GPU did not
  // time, no bar below half a microsecond, ten # for the costliest beside it.
  bench.check("Inspect.cpp/column", [](Rows &rows) {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    struct Asked {
      float milliseconds;
      float most;
      bool has;
      bool untimed;
    };
    for (const Asked &asked : {Asked{0.0f, 0.0f, false, false},
                               Asked{1.0f, 2.0f, false, false},
                               Asked{0.0f, 0.0f, true, true},
                               Asked{0.5f, 1.0f, true, true},
                               Asked{0.0f, 0.0f, true, false},
                               Asked{0.0004f, 1.0f, true, false},
                               Asked{0.0005f, 0.0005f, true, false},
                               Asked{0.05f, 1.0f, true, false},
                               Asked{0.5f, 1.0f, true, false},
                               Asked{1.0f, 1.0f, true, false},
                               Asked{1000.5f, 2000.0f, true, false},
                               Asked{nan, 1.0f, true, false}})
      rows.row(std::format(
          "{} of {}{}{} -> {}",
          number_text(asked.milliseconds),
          number_text(asked.most),
          asked.has ? "" : ", none",
          asked.untimed ? ", untimed" : "",
          escaped(column(asked.milliseconds, asked.most, asked.has, asked.untimed))));
  });

  // Each node's parent by the longest name its own starts with, up to a dot, and what
  // each costs with the nodes inside it, as the schedule may order them: a parent before
  // its nodes, or after one, as a node with reads of its own waits for its writers.
  bench.check("Inspect.cpp/tree_of", [](Rows &rows) {
    const auto treed = [&](std::string_view what, const std::vector<Cost> &costs) {
      const auto tree = ::tree_of(costs);
      std::string text;
      for (std::size_t at = 0; at < costs.size(); ++at)
        text += std::format("{}{} under {}, cpu {}",
                            text.empty() ? "" : "; ",
                            costs[at].node,
                            tree.parents[at] == static_cast<std::size_t>(-1)
                                ? std::string("none")
                                : std::string(costs[tree.parents[at]].node),
                            number_text(tree.sums[at].cpu));
      rows.row(std::format("{} -> {}", what, text));
    };
    treed("none", {});
    treed("g, g.p, g.p.c, w",
          {cost("g", 1), cost("g.p", 2), cost("g.p.c", 4), cost("w", 8)});
    treed("g, g.p.c, w, g.p: g.p waits for w",
          {cost("g", 1), cost("g.p.c", 4), cost("w", 8), cost("g.p", 2)});
    treed("g.p.c, g.p, g: each before its parent",
          {cost("g.p.c", 4), cost("g.p", 2), cost("g", 1)});
    treed("a, a.b.c: no a.b between", {cost("a", 1), cost("a.b.c", 4)});
    treed("a.b, a, ab: ab is no node inside a",
          {cost("a.b", 2), cost("a", 1), cost("ab", 8)});
    treed(".a, a.: dots at the ends", {cost(".a", 1), cost("a.", 2), cost("a", 4)});
  });

  // The view as folders: each view it hosts, the top's files, then each node a folder,
  // its files and the nodes inside it under it, what each is beside it in one column.
  bench.check("Inspect.cpp/Inspect::ls", [](Rows &rows) {
    Framed frame(rows);
    frame.ran(rows, "the project", ls_line);
    frame.view = View{.name = "none", .file = frame.place / "empty" / "view.vlp"};
    frame.ran(rows, "a view of nothing", ls_line);
    frame.view.nodes = {{.name = "root"}};
    frame.ran(rows, "a view of only its top, holding no file", ls_line);
  });

  // Where the graph is, as cd answers it, from where vulpen started, while a graph runs
  // and the line addresses the view it shows: the view whole at the top of the view
  // vulpen started with and at the view's own; a node's folder, its inside, by the user
  // of a recipe too; else a folder, empty or gone too. The view whole with no graph, and
  // for a line addressing a view the graph does not show.
  bench.check("Inspect.cpp/Inspect::here", [](Rows &rows) {
    const auto from_start = [](const std::filesystem::path &path) {
      return path.lexically_proximate(std::filesystem::current_path()).generic_string();
    };
    const auto at = [&](std::string_view what, const auto &where) {
      Framed frame(rows);
      frame.commands.listed = std::vector<std::string>{"cd [<folder>]"};
      frame.commands.now = "proj";
      frame.commands.answer = where(frame);
      frame.ran(rows, what, ls_line);
    };
    at("at the top of the view vulpen started with",
       [](const Framed &) { return std::string("/"); });
    at("at the view's top", [&](const Framed &frame) { return from_start(frame.proj); });
    at("in a's folder",
       [&](const Framed &frame) { return from_start(frame.proj / "a"); });
    at("in a.b's folder",
       [&](const Framed &frame) { return from_start(frame.proj / "a" / "b"); });
    at("in the folder of c, which uses a recipe",
       [&](const Framed &frame) { return from_start(frame.place / "library" / "bar"); });
    at("in a folder no node is",
       [&](const Framed &frame) { return from_start(frame.proj / "stray"); });
    at("in an empty folder",
       [&](const Framed &frame) { return from_start(frame.place / "empty"); });
    at("in a folder not there",
       [&](const Framed &frame) { return from_start(frame.place / "gone"); });
    Framed none(rows);
    none.commands.listed = std::vector<std::string>{};
    none.ran(rows, "no graph runs", ls_line);
    Framed other(rows);
    other.commands.listed = std::vector<std::string>{"cd [<folder>]"};
    other.commands.now = "inner";
    other.views["inner"] =
        View{.name = "inner", .file = other.proj / "inner" / "view.vlp"};
    other.ran(rows, "the line addresses a view the graph does not show", ls_line);
  });

  // A node in the manifest's words, its folder, the files it holds with their lines, and
  // its connections; a view it hosts; a node inside a recipe a node uses, by the params
  // the user sets on it; a connection by its name; a file or a folder by its path;
  // refused for none of them.
  bench.check("Inspect.cpp/Inspect::info", [](Rows &rows) {
    Framed frame(rows);
    const auto informed = [&](std::string_view what, std::string name) {
      frame.ran(rows, what, info_line, {std::move(name)});
    };
    informed("a, a node", "a");
    informed("a.b, a node inside a", "a.b");
    informed("root, the top", "root");
    informed("d, dropped from a recipe", "d");
    informed("inner, a view it hosts", "inner");
    informed("c, a node that uses a recipe", "c");
    informed("c.x, a node inside the recipe c uses", "c.x");
    informed("c.typo, no node of the recipe c uses", "c.typo");
    informed("a.typo, a holding no recipe", "a.typo");
    informed("A.comp by its path", (frame.proj / "a" / "A.comp").string());
    informed("picture.png by its path, no text",
             (frame.proj / "a" / "picture.png").string());
    informed("proj/a by its path", (frame.proj / "a").string());
    informed("proj/a/ by its path", (frame.proj / "a" / "").string());
    informed("proj/stray by its path, a folder no node names",
             (frame.proj / "stray").string());
    informed("proj by its path, the top's folder", frame.proj.string());
    informed("gone", "gone");
    informed("the root of the file system", "/");
    informed("out, a connection by its name", "out");
    informed("window, a connection from the view inner", "window");
    // A connection named as a node is: the node's words, as the node wins.
    Framed clash(rows);
    clash.view.connections.push_back(
        {.name = "a", .from = {"a.b", "out"}, .to = {{"d", "in"}}});
    clash.ran(rows, "a, a node and a connection both", info_line, {"a"});
    // A view hosted beside another that writes its window too: its own connection alone.
    Framed beside(rows);
    beside.view.children.push_back(
        {.name = "other", .file = beside.proj / "other" / "view.vlp"});
    beside.view.connections.push_back(
        {.name = "window2", .from = {"other", ""}, .to = {{"a", "under"}}});
    beside.ran(rows, "inner, beside another view writing a window", info_line, {"inner"});
    // A node inside the recipe a node inside d uses: d, dropped, uses none, so the name
    // goes on to d.used.
    Framed nested(rows);
    nested.view.nodes.push_back(
        {.name = "d.used", .recipe = "parts/join", .params = {{"y.k", "v"}}});
    nested.unfolded.nodes.push_back(
        {.name = "d.used.y", .folder = nested.place / "library" / "join" / "y"});
    nested.ran(rows,
               "d.used.y, inside the recipe d.used uses, d using none",
               info_line,
               {"d.used.y"});
    // A node the view as it runs holds, which no recipe a node uses brings, as one the
    // manifest no longer names.
    Framed running(rows);
    running.unfolded.nodes.push_back({.name = "zz", .folder = running.proj / "zz"});
    running.ran(rows, "zz, which only the view as it runs holds", info_line, {"zz"});
  });

  // With no name, each the graph has selected, under a header of its own: a node, a view
  // it hosts, a file or a folder by its path; refused where nothing selects, or nothing
  // is selected.
  bench.check("Inspect.cpp/Inspect::info_selected", [](Rows &rows) {
    Framed frame(rows);
    const auto selected = [&](std::string_view what, std::string answer) {
      frame.commands.listed = std::vector<std::string>{"selected"};
      frame.commands.answer = std::move(answer);
      frame.ran(rows, what, info_line);
    };
    frame.commands.listed = std::vector<std::string>{"select <node>"};
    frame.ran(rows, "nothing here selects", info_line);
    selected("a node", "a.b");
    selected("a node, the answer ending in a line break, as each reply does", "a.b\n");
    // Paths as the graph answers selected, with / on every system (generic_string).
    selected("a view, a file, a folder",
             std::format("inner\n{}\n{}/",
                         (frame.proj / "a" / "notes.md").generic_string(),
                         (frame.proj / "a" / "b").generic_string()));
    selected("nothing", "nothing is selected");
    selected("c.x, a node inside the recipe c uses", "c.x");
    selected("stray, a folder no node names", "stray");
    selected("c.x and a", "c.x\na");
    selected("a file not there", (frame.proj / "gone.txt").generic_string());
  });

  // What each node of the view costs, as a tree, each bar to the costliest beside it, a
  // node holding others counting theirs, and the barriers before a node's pass; a node
  // that neither cooks nor runs, nor holds one that does, has no row; with a node, that
  // node's; refused before the view runs a node, or for a node it does not run.
  bench.check("Inspect.cpp/Inspect::stats", [](Rows &rows) {
    Framed frame(rows);
    frame.ran(rows, "none run yet", stats_line);
    const std::vector<Cost> project{cost("root", 0.1f),
                                    cost("a", 1.0f, 2.0f),
                                    cost("a.b", 0.5f),
                                    cost("c", 0.0f),
                                    cost("c.x", 0.0f, 0.0f, false),
                                    cost("c.y", 0.25f),
                                    cost("d", 0.0f)};
    frame.ran(rows, "the project", stats_line, {}, project);
    frame.ran(rows, "probe stats a", stats_line, {"a"}, project);
    frame.ran(rows, "probe stats c, untimed inside", stats_line, {"c"}, project);
    frame.ran(rows, "probe stats gone", stats_line, {"gone"}, project);
    frame.ran(rows,
              "g waiting for w, which g.p reads: g, g.p.c, w, g.p",
              stats_line,
              {},
              {cost("g", 1.0f), cost("g.p.c", 4.0f), cost("w", 8.0f), cost("g.p", 2.0f)});
    frame.ran(rows,
              "names longer than the header",
              stats_line,
              {},
              {cost("ide.menubar.bar", 0.125f), cost("ide.menubar.bar.items", 0.0625f)});
    // A node that cooked in no time the clock could tell: 0.000, which only an untimed
    // pass shows as ?.
    frame.ran(rows,
              "a node that cooked in no measurable time",
              stats_line,
              {},
              {Cost{.node = "z", .cooks = true}, cost("y", 1.0f)});
    // The barriers placed before a node's pass (V10): a node holding others counts
    // theirs, the frame every node's, and one alone is a barrier.
    std::vector<Cost> waiting{cost("s", 0.0f),
                              cost("s.a", 0.5f, 1.0f),
                              cost("s.b", 0.5f, 1.0f),
                              cost("t", 1.0f)};
    waiting[1].barriers = 1;
    waiting[2].barriers = 2;
    frame.ran(rows, "barriers before the passes of s.a and s.b", stats_line, {}, waiting);
    frame.ran(rows, "probe stats s.a, its one barrier", stats_line, {"s.a"}, waiting);
  });
}

} // namespace VP::bench
