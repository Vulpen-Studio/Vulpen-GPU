#include "docking/Docking.cpp"

// A second part in this one file, for the claim that the docking reads a bar's params as
// the bar does: its entry takes a name of its own, as the bench gives one a case.
#undef VP_MODULE_ENTRY
#define VP_MODULE_ENTRY vp_bench_part_bar
#include "bar/Bar.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Desk.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's ide/docking, what it reads of a view (Docks.h, Places.h): which dock's
// split seats a node, what a panel and a stack's half hold, which panel holds a node,
// where a panel's marks lie, and the words a line's share and a panel's kind are read
// from. The desk below is three panels in two docks, the editor's panel holding a stack
// of an editor and a graph.
// The list of a kind's panels (List.h) is asked by stories of its own, and the part's
// commands by a person's lines to the ide's own desk (Desk.h).

namespace VP::bench {

namespace domain {
// A side a panel moves to, or the middle, or a word that is none.
struct Side {};
// A bar's edge, its size and its seam as a manifest gives them, and words the bar
// refuses. No size of inf or of nothing: the engine refuses both as no number, so no
// such bar runs, while the bench's bind lets them through as 0.
struct BarEdge {};
struct BarSize {};
struct BarSeam {};
} // namespace domain

template <> struct Gen<domain::BarEdge> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"top", "bottom", "left", "right", ""};
  }
  static std::string random(Random &random) {
    const std::vector<std::string> all = edges();
    return all[random.below(all.size())];
  }
};

template <> struct Gen<domain::BarSize> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"0",
            "0.001",
            "0.25",
            "0.5",
            "0.999",
            "1",
            "2",
            "3",
            "7",
            "255",
            "4294967295",
            "4294967296",
            "1e10",
            "1.5",
            "-1",
            "nan",
            "a"};
  }
  static std::string random(Random &random) {
    return random.below(2) == 0 ? std::to_string(random.below(40))
                                : std::format("0.{:03}", random.below(1000));
  }
};

template <> struct Gen<domain::BarSeam> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"no", "yes", ""};
  }
  static std::string random(Random &random) {
    const std::vector<std::string> all = edges();
    return all[random.below(all.size())];
  }
};

template <> struct Gen<domain::Side> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"left", "right", "top", "bottom", "middle", "", "Left"};
  }
  static std::string random(Random &random) {
    const std::vector<std::string> all = edges();
    return all[random.below(all.size())];
  }
};

namespace {

using worlds::connection;
using worlds::node;

Node made(std::string name, std::string_view recipe, std::vector<Param> params = {}) {
  Node made = node(std::move(name), std::move(params));
  made.recipe = recipe;
  return made;
}

// A desk as the docking reads it: ide.dock seats ide.top above the terminal's panel, and
// ide.top the tree's panel left of the editor's, whose room goes to the stack ide.pile,
// an editor in its first half and a graph in the second, which it shows. The outer
// dock's ratio as given, so 1 hides the terminal's panel.
View desk(std::string_view outer = "0.65") {
  View view{.name = "ide"};
  view.nodes = {made("ide.dock",
                     "dock",
                     {{"split.axis", "y"}, {"split.ratio", std::string(outer)}}),
                made("ide.top", "dock", {{"split.axis", "x"}, {"split.ratio", "0.3"}}),
                made("ide.tree-panel", "panel"),
                made("ide.editor-panel", "panel"),
                made("ide.terminal-panel", "panel"),
                made("ide.pile", "stack", {{"switch.shown", "second"}}),
                node("ide.tree"),
                node("ide.editor"),
                node("ide.graph"),
                node("ide.terminal")};
  view.connections = {
      connection("top", "ide.dock.split.first", {"ide.top.split.area"}),
      connection(
          "terminal-panel", "ide.dock.split.second", {"ide.terminal-panel.bar.area"}),
      connection("tree-panel", "ide.top.split.first", {"ide.tree-panel.bar.area"}),
      connection("editor-panel", "ide.top.split.second", {"ide.editor-panel.bar.area"}),
      connection("tree", "ide.tree-panel.bar.rest", {"ide.tree.area"}),
      connection("tree-tabs", "ide.tree.tabs", {"ide.tree-panel.tabs.items"}),
      connection("terminal", "ide.terminal-panel.bar.rest", {"ide.terminal.area"}),
      connection("terminal-tabs", "ide.terminal.tabs", {"ide.terminal-panel.tabs.items"}),
      connection("pile", "ide.editor-panel.bar.rest", {"ide.pile.switch.area"}),
      connection("pile-tabs", "ide.pile.tabs.tabs", {"ide.editor-panel.tabs.items"}),
      connection(
          "editor", "ide.pile.switch.first", {"ide.editor.area", "ide.pile.tabs.area"}),
      connection("graph", "ide.pile.switch.second", {"ide.graph.area"}),
      connection("editor-tabs", "ide.editor.tabs", {"ide.pile.tabs.first-tabs"}),
      connection("graph-tabs", "ide.graph.tabs", {"ide.pile.tabs.second-tabs"})};
  return view;
}

std::string said(const VP::Endpoint &end) {
  return std::format("{}.{}", end.node, end.port);
}

std::string said(const std::optional<::Content> &content) {
  if (!content)
    return "none";
  std::string area;
  for (const VP::Endpoint &to : content->area)
    area.append(area.empty() ? "" : ", ").append(said(to));
  return std::format("room to {}; tabs from {}", area, said(content->tabs));
}

std::string said(const std::optional<::Holder> &holder) {
  if (!holder)
    return "none";
  std::string halves;
  for (const auto &[stack, half] : holder->halves)
    halves += std::format(", in {} half {}", stack, half);
  return holder->panel + halves;
}

std::string said(const std::vector<std::string> &names) {
  std::string all;
  for (const std::string &name : names)
    all.append(all.empty() ? "" : ", ").append(name);
  return all.empty() ? "none" : all;
}

// Every name a row asks the desk of: its docks' splits, its panels' bars, its panels,
// its stack and its contents, and one it does not hold.
constexpr std::string_view asked[] = {"ide.dock.split",
                                      "ide.top.split",
                                      "ide.tree-panel.bar",
                                      "ide.editor-panel.bar",
                                      "ide.terminal-panel.bar",
                                      "ide.tree-panel",
                                      "ide.editor-panel",
                                      "ide.terminal-panel",
                                      "ide.pile",
                                      "ide.pile.switch",
                                      "ide.tree",
                                      "ide.editor",
                                      "ide.graph",
                                      "ide.terminal",
                                      "ide.none"};

// A list's story as one row, its steps apart by "; ", each said with what came of it:
// "open graph 300 1" lists two graph panels at x 300 under a menubar 20 high at cook 1,
// "at 300 30 2" is a frame with the pointer there at cook 2, and "press" a press. A cell
// is 10 by 20, and a label 7 characters, so the list is 110 wide either side and 60 tall.
std::string story(std::string_view steps) {
  VP_VIEW::Items items;
  ::List list;
  list.bind(items);
  std::string told;
  for (std::size_t from = 0; from < steps.size();) {
    const std::size_t end = std::min(steps.find("; ", from), steps.size());
    const std::string step(steps.substr(from, end - from));
    from = end + 2;
    std::istringstream words(step);
    std::string verb, kind;
    words >> verb;
    std::string came = "then";
    if (verb == "open") {
      std::int32_t x = 0;
      std::uint64_t cook = 0;
      words >> kind >> x >> cook;
      VP_VIEW::Items panels(2);
      panels[0].label = kind + " 1";
      panels[1].label = kind + " 2";
      came = list.open(kind, std::move(panels), {x, 20}, cook) ? "opened" : "stays shut";
    } else if (verb == "at") {
      float x = 0, y = 0;
      std::uint64_t cook = 0;
      words >> x >> y >> cook;
      list.follow({10, 20}, {x, y}, cook);
      came = list.shows() ? "shows " + items.front().label.substr(0, 5) : "shut";
    } else if (verb == "press") {
      list.pressed();
    }
    told += std::format("{}{}: {}", told.empty() ? "" : "; ", step, came);
  }
  return told;
}

} // namespace

// A desk's stories, each from the desk as laid: what a person types and the words the
// harness knows (Desk::step), the steps apart by "; ", ~ the desk's node. Each step's row
// leads with the story and its number, as a record sorts its rows. A step nine times has
// none, as the step after it says what it did.
constexpr std::string_view nine_times = "nine times ";
struct Story {
  std::string_view name;
  std::string_view steps;
};

std::vector<std::string> told(Desk<::Docking> &desk, const Story &story) {
  std::vector<std::string> rows;
  std::size_t number = 0;
  for (std::size_t from = 0; from < story.steps.size();) {
    const std::size_t end = std::min(story.steps.find("; ", from), story.steps.size());
    const std::string step(story.steps.substr(from, end - from));
    from = end + 2;
    ++number;
    if (step.starts_with(nine_times))
      for (std::size_t run = 0; run < 9; ++run)
        desk.step(step.substr(nine_times.size()));
    else
      rows.push_back(
          std::format("{} {:02}: {} {}", story.name, number, step, desk.step(step)));
  }
  return rows;
}

// projects: those whose desks stand beside the start view's.
void tell(Rows &rows,
          std::span<const Story> stories,
          std::string_view docking = desk_docking,
          std::span<const std::string_view> projects = {}) {
  Recipes recipes;
  const View ide =
      rows.quiet([&] { return Desk<::Docking>::laid(rows, recipes, projects); });
  for (const Story &story : stories)
    // Written once the desk went, as its log prints until then.
    for (std::string &row : rows.quiet([&] {
           Desk<::Docking> desk(rows, recipes, ide, docking);
           return told(desk, story);
         }))
      rows.row(std::move(row));
}

void cases(Bench &bench) {
  bench.sweep("Docks.h/share_of", ::share_of, domain::Word{}, domain::Side{});
  bench.sweep("Docks.h/kind_of", ::kind_of, domain::NodePath{});
  bench.sweep("Docks.h/has_kind", ::has_kind, domain::Name{}, domain::Name{});
  bench.check("Docks.h/has_kind", [](Rows &rows) {
    for (const std::string_view kind :
         {"graph", "terminal", "term", "", "graph, terminal"})
      rows.row(std::format("\"graph, terminal\" has {}: {}",
                           escaped(kind),
                           ::has_kind("graph, terminal", kind)));
  });
  bench.sweep("Docks.h/parent_of", ::parent_of, domain::NodePath{});
  bench.sweep("Docks.h/top_of", ::top_of, domain::NodePath{}, domain::NodePath{});
  bench.sweep("Docks.h/seated_by", ::seated_by, domain::NodePath{});
  bench.holds(
      "Docks.h/kind_of",
      "a kind holds no dot and ends in no digit",
      [](std::string_view panel) {
        const std::string_view kind = ::kind_of(panel);
        return kind.find('.') == std::string_view::npos &&
               (kind.empty() || kind.back() < '0' || kind.back() > '9');
      },
      domain::NodePath{});

  bench.sweep("Places.h/strip_length", ::strip_length);
  bench.sweep("Places.h/close_of", ::close_of);
  bench.sweep("Places.h/plus_of", ::plus_of);
  // A share that is no number shows as one word, whichever sign the machine gave it.
  bench.sweep("Places.h/share_in", [](std::pair<float, float> place, float share) {
    const float answer = ::share_in(place, share);
    return std::isnan(answer) ? std::numeric_limits<float>::quiet_NaN() : answer;
  });
  bench.sweep("Places.h/chats_of", ::chats_of, domain::NodePath{});
  bench.sweep("Places.h/chats_line", ::chats_line, domain::NodePath{});

  bench.check("Docks.h/seating_of", [](Rows &rows) {
    for (const std::string_view outer : {"0.65", "1", "0", ""}) {
      const View view = desk(outer);
      for (const std::string_view name : asked)
        if (const std::optional<::Seating> seating = ::seating_of(view, name))
          rows.row(std::format("the outer dock at {}: {} sits in {} half {} at {}{}{}",
                               escaped(outer),
                               name,
                               seating->split,
                               seating->half,
                               seating->ratio,
                               seating->gives_none(seating->half) ? ", given none" : "",
                               ::hidden(view, name) ? ", hidden" : ""));
        else
          rows.row(
              std::format("the outer dock at {}: {} sits in none", escaped(outer), name));
    }
  });
  bench.check("Docks.h/first_panel", [](Rows &rows) {
    const View view = desk("1");
    for (const std::string_view name : asked) {
      const std::vector<std::string> one{std::string(::seated_by(name))};
      rows.row(std::format("{}: first {}; hidden in it {}; the splits down to {} are {}; "
                           "it sits at {}",
                           name,
                           escaped(::first_panel(view, name)),
                           said(::hidden_in(view, name)),
                           one.front(),
                           said(::ways_of(view, one)),
                           ::seat_of(view, name)));
    }
  });
  bench.check("Docks.h/content_of", [](Rows &rows) {
    const View view = desk();
    for (const std::string_view name : asked) {
      const std::optional<::Content> content = ::content_of(view, name);
      rows.row(std::format(
          "{} holds: {}{}",
          name,
          said(content),
          content ? std::format("; its stack {}", escaped(::stack_of(view, *content)))
                  : std::string()));
    }
    for (const std::size_t half : {std::size_t{0}, std::size_t{1}})
      rows.row(std::format(
          "ide.pile's half {} holds: {}", half, said(::half_of(view, "ide.pile", half))));
    rows.row("the tree's panel's half holds: " +
             said(::half_of(view, "ide.tree-panel", 0)));
  });
  bench.check("Docks.h/holder_of", [](Rows &rows) {
    const View view = desk();
    for (const std::string_view name : asked)
      rows.row(
          std::format("{}: its room comes from {}; held as a node inside by {}; alone "
                      "in its panel {}",
                      name,
                      said(::holder_of(view, name)),
                      said(::holding(view, name)),
                      ::alone(view, name)));
  });
  bench.check("Places.h/shown_content", [](Rows &rows) {
    const View view = desk();
    rows.row(std::format("ide.pile shows half {}", ::shown_in(view, "ide.pile")));
    rows.row(std::format("a stack that says none shows half {}",
                         ::shown_in(view, "ide.none")));
    for (const std::string_view panel :
         {"ide.tree-panel", "ide.editor-panel", "ide.terminal-panel", "ide.none"})
      rows.row(
          std::format("{} shows: {}; holds ide.graph {}; without a strip {}; holding "
                      "nothing {}",
                      panel,
                      said(::shown_content(view, panel)),
                      ::holds(view, panel, "ide.graph"),
                      ::stripless(view, panel),
                      ::holds_nothing(view, panel)));
    for (const std::string_view name : {"ide.editor", "ide.graph", "ide.tree"})
      if (const std::optional<::Holder> holder = ::holder_of(view, name))
        rows.row(std::format(
            "to bring {} to the front: {}", name, said(::fronts(view, *holder))));
  });
  // The places a docking's param holds, read and written again; refused where a word is
  // no place, as a hand may leave it.
  bench.check("Kept.h/places_of", [](Rows &rows) {
    for (const std::string_view text : {"",
                                        "tree-panel:0:0.125:0:0.65",
                                        "a:0:1:0:1,b.c:0.1:0.2004:0.25:1",
                                        "tree-panel",
                                        "tree-panel:0:0.125:0",
                                        ":0:1:0:1",
                                        "a:0:1:0:",
                                        "a:0:1:0:1x",
                                        "a:0:1:0:1,,b"})
      try {
        std::vector<::OldPlace> places = ::places_of(text);
        for (::OldPlace &place : places)
          place.panel = "ide.desks.cli." + place.panel;
        rows.row(std::format("{} -> {}",
                             show(text, rows.names()),
                             ::places_named("ide.desks.cli.docking", places)));
      } catch (const std::exception &refused) {
        rows.row(
            std::format("{} -> refused: {}", show(text, rows.names()), refused.what()));
      }
  });
  bench.check("List.h/List", [](Rows &rows) {
    for (const std::string_view steps :
         {// The pointer on it, along the menubar, and off it either side and below.
          "open graph 300 1; at 300 30 2; at 300 5 3",
          "open graph 300 1; at 190 30 2; at 189 30 3",
          "open graph 300 1; at 410 30 2; at 411 30 3",
          "open graph 300 1; at 300 80 2; at 300 81 3",
          "open graph 300 1; at 189 5 2",
          // A press shuts it the next frame, and its button's line finds it shut.
          "open graph 300 1; press; at 300 30 2; open graph 300 3; open graph 300 4",
          "open graph 300 1; press; at 300 30 2; open graph 300 6; at 300 30 7",
          "open graph 300 1; press; at 300 30 2; open graph 300 7",
          "open graph 300 1; press; at 300 30 2; open notes 300 3; at 300 30 4",
          // The pointer going off shuts it and holds no kind shut.
          "open graph 300 1; at 600 30 2; open graph 300 3; at 300 30 4",
          // A list opened over another, and a press before the line of the same frame.
          "open graph 300 1; open notes 320 2; at 320 30 3",
          "open graph 300 1; press; open graph 300 1; at 300 30 2",
          // No list: a frame and a press do nothing.
          "at 300 30 1; press; at 300 30 2; open graph 300 3; at 300 30 4"})
      rows.row(story(steps));
  });
  // The docking and the bar cut by one function (bar_cut), each reading the bar's params
  // itself: here the docking's reading is held to the bar part's own cook (bug 35).
  bench.holds(
      "Places.h/rest_of",
      "what the docking reads as a bar's rest is the rest the bar part cuts, for every "
      "bar the part takes",
      [](const std::string &edge,
         const std::string &size,
         const std::string &seam,
         const VP_VIEW::Rect &area,
         const VP_VIEW::Metrics &font) {
        Running<Bar> bar({{"edge", edge}, {"size", size}, {"seam", seam}});
        try {
          bar.bound();
        } catch (...) {
          return true;
        }
        bar.port<VP_VIEW::Rect>("area") = area;
        bar.port<VP_VIEW::Metrics>("font") = font;
        bar.cooked();
        const VP_VIEW::Rect cut = bar.port<VP_VIEW::Rect>("rest");
        const VP_VIEW::Rect read = ::rest_of(
            made("bar", "bar", {{"edge", edge}, {"size", size}, {"seam", seam}}),
            area,
            font.font.cell);
        return cut.offset == read.offset && cut.extent == read.extent;
      },
      domain::BarEdge{},
      domain::BarSize{},
      domain::BarSeam{},
      domain::Type{},
      domain::Type{});
  bench.check("Docking.cpp/panel hide", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"each hides, hides again and shows",
         "panel hide ~.tree-panel; panel hide ~.tree-panel; panel show ~.tree-panel; "
         "panel show ~.tree-panel; panel hide ~.editor-panel; panel show ~.editor-panel; "
         "panel hide ~.graph-panel; panel show ~.graph-panel; panel hide ~.output-panel; "
         "panel show ~.output-panel; panel hide ~.terminal-panel; panel show "
         "~.terminal-panel"},
        {"two in a dock inside, shown as they hid",
         "panel hide ~.graph-panel; panel hide ~.output-panel; panel show ~.graph-panel; "
         "panel show ~.output-panel"},
        {"two in a dock inside, shown the other way round",
         "panel hide ~.graph-panel; panel hide ~.output-panel; panel show "
         "~.output-panel; panel show ~.graph-panel"},
        {"all but one, and all back",
         "panel hide ~.tree-panel; panel hide ~.editor-panel; panel hide ~.graph-panel; "
         "panel hide ~.output-panel; panel hide ~.terminal-panel; panel show "
         "~.editor-panel; panel show ~.graph-panel; panel show ~.terminal-panel; panel "
         "show ~.tree-panel; panel show ~.output-panel"},
        {"by a node a panel holds, a kind or a name that is none",
         "panel hide ~.tree; panel hide ~.tree.folders; panel show ~.tree.folders; panel "
         "hide ~.output; panel show ~.output; panel hide ~.terminal.command-line; panel "
         "show ~.terminal.command-line; panel hide tree; panel show tree; panel hide ~; "
         "panel show ~; panel hide ~.dock; panel show ~.dock"},
        {"a ratio set while it hides",
         "panel hide ~.terminal-panel; param set ~.dock.split ratio 0.4; panel show "
         "~.terminal-panel; panel hide ~.terminal-panel; panel show ~.terminal-panel"},
        {"another ratio set while it hides",
         "param set ~.top.split ratio 0.3; panel hide ~.terminal-panel; param set "
         "~.top.split ratio 0.7; panel show ~.terminal-panel"},
        {"before the docks have a room, which the panels wait for",
         "room 0 0; swap; panel hide ~.terminal-panel; panel hide ~.output-panel; panel "
         "show ~.terminal-panel; panel show ~.output-panel; panel move ~.tree-panel "
         "~.graph-panel left; room 1280 700"},
        {"shown before the docks have a room, and hidden again",
         "room 0 0; swap; panel hide ~.terminal-panel; panel show ~.terminal-panel; "
         "panel hide ~.terminal-panel; room 1280 700"},
        {"a seam where another panel comes back",
         "param set ~.side.split ratio 0.8; panel hide ~.terminal-panel; param set "
         "~.side.split ratio 0.8; panel hide ~.output-panel; panel show "
         "~.terminal-panel; panel show ~.output-panel"},
        {"two, one of them moved meanwhile",
         "panel hide ~.output-panel; panel hide ~.terminal-panel; panel move "
         "~.tree-panel ~.graph-panel bottom; panel show ~.terminal-panel; panel show "
         "~.output-panel"},
    };
    tell(rows, stories);
    // Another desk's panel, hid by this docking while that desk's is not in the chain
    // yet: its place is not this one's to keep.
    static constexpr Story others[] = {
        {"another desk's panel",
         "host wave; panel hide ide.desks.wave.output-panel; panel show "
         "ide.desks.wave.output-panel; panel hide ~.output-panel"},
    };
    static constexpr std::array<std::string_view, 1> projects{"wave"};
    tell(rows, others, desk_docking, projects);
  });
  bench.check("Docking.cpp/panel maximize", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"each twice",
         "panel maximize ~.tree-panel; panel maximize ~.tree-panel; panel maximize "
         "~.editor-panel; panel maximize ~.editor-panel; panel maximize ~.graph-panel; "
         "panel maximize ~.graph-panel; panel maximize ~.output-panel; panel maximize "
         "~.output-panel; panel maximize ~.terminal-panel; panel maximize "
         "~.terminal-panel"},
        {"with one hidden before, which stays so",
         "panel hide ~.output-panel; panel maximize ~.graph-panel; panel maximize "
         "~.graph-panel; panel show ~.output-panel; panel hide ~.terminal-panel; panel "
         "maximize ~.tree-panel; panel maximize ~.tree-panel; panel show "
         "~.terminal-panel"},
        {"one while another is",
         "panel maximize ~.graph-panel; panel maximize ~.editor-panel; panel maximize "
         "~.editor-panel; panel maximize ~.graph-panel; panel maximize ~.graph-panel"},
        {"a show or a hide while one is",
         "panel maximize ~.graph-panel; panel show ~.terminal-panel; panel maximize "
         "~.graph-panel; panel maximize ~.graph-panel; panel maximize ~.graph-panel; "
         "panel hide ~.graph-panel; panel show ~.graph-panel; panel maximize "
         "~.terminal-panel; panel hide ~.tree-panel; panel maximize ~.terminal-panel"},
        {"a ratio set while one is",
         "panel maximize ~.graph-panel; param set ~.dock.split ratio 0.4; panel maximize "
         "~.graph-panel; panel maximize ~.graph-panel"},
        {"a move while one is",
         "panel maximize ~.graph-panel; panel move ~.graph-panel ~.tree-panel left; "
         "panel maximize ~.graph-panel; panel maximize ~.graph-panel"},
        {"a move of another while one is",
         "panel maximize ~.graph-panel; panel move ~.tree-panel ~.graph-panel right; "
         "panel maximize ~.graph-panel"},
        {"by a node one holds, a kind, or a name that is none",
         "panel maximize ~.output; panel maximize ~.output; panel maximize "
         "~.graph.graph; panel maximize ~.graph.graph; panel maximize graph; panel "
         "maximize ~.dock; panel maximize ~.none"},
        {"by a tab behind another",
         "panel move ~.graph-panel ~.graph-panel middle; panel maximize ~.graph.graph; "
         "panel maximize ~.graph2.graph; panel maximize ~.graph2.graph"},
        {"the one maximized moves out of its dock",
         "panel maximize ~.graph-panel; panel show ~.terminal-panel; panel move "
         "~.graph-panel ~.terminal-panel right; panel maximize ~.graph-panel"},
        {"the one maximized closes",
         "panel move ~.graph-panel ~.graph-panel right; panel maximize ~.graph2-panel; "
         "panel close ~.graph2-panel; panel maximize ~.graph-panel; panel maximize "
         "~.graph-panel"},
        {"a panel beside the whole desk while one is",
         "panel hide ~.output-panel; panel maximize ~.graph-panel; panel move "
         "~.tree-panel ~.dock right; panel maximize ~.graph-panel; panel show "
         "~.output-panel"},
        {"panels hidden in the room it holds",
         "panel maximize ~.graph-panel; panel move ~.tree-panel ~.graph-panel right; "
         "panel move ~.graph-panel ~.graph-panel right; panel hide ~.graph2-panel; panel "
         "maximize ~.graph-panel; panel show ~.graph2-panel"},
        {"a dock in the room it holds moves",
         "panel maximize ~.graph-panel; panel move ~.tree-panel ~.graph-panel right; "
         "panel move ~.editor-panel ~.tree-panel right; panel move ~.tree-panel ~.dock "
         "left; panel maximize ~.graph-panel"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/a desk whose docking comes anew", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"a panel hidden before shows after",
         "panel hide ~.terminal-panel; swap; panel show ~.terminal-panel"},
        {"one in a dock inside",
         "panel hide ~.tree-panel; panel hide ~.output-panel; swap; panel show "
         "~.output-panel; panel show ~.tree-panel"},
        {"a panel maximized before, then again",
         "panel hide ~.output-panel; panel maximize ~.graph-panel; swap; panel maximize "
         "~.graph-panel; panel show ~.output-panel"},
        {"a kind closed before",
         "panel close ~.tree-panel; swap; panel show ~.tree-panel"},
        {"a seam set over a hidden panel's place before",
         "panel hide ~.output-panel; param set ~.dock.split ratio 0.4; swap; panel show "
         "~.output-panel"},
        {"a panel moved into the maximized one's room before",
         "panel maximize ~.graph-panel; panel move ~.terminal-panel ~.graph-panel "
         "bottom; panel hide ~.terminal-panel; swap; panel show ~.terminal-panel; swap; "
         "panel maximize ~.graph-panel"},
        {"copies a move added",
         "panel move ~.graph-panel ~.graph-panel right; panel move ~.terminal-panel "
         "~.terminal-panel right; swap; panel close ~.graph2-panel; panel close "
         "~.terminal2-panel"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/panel move", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"to each side of another",
         "panel move ~.tree-panel ~.terminal-panel left; panel move ~.tree-panel "
         "~.terminal-panel right; panel move ~.tree-panel ~.terminal-panel top; panel "
         "move ~.tree-panel ~.terminal-panel bottom"},
        {"and back where it was",
         "panel move ~.output-panel ~.editor-panel right; panel move ~.output-panel "
         "~.graph-panel bottom"},
        {"its share given",
         "panel move ~.tree-panel ~.graph-panel left 0.2; panel move ~.tree-panel "
         "~.graph-panel right 0.8; panel move ~.tree-panel ~.graph-panel top 0; panel "
         "move ~.tree-panel ~.graph-panel top 1; panel move ~.tree-panel ~.graph-panel "
         "top word; panel move ~.tree-panel ~.graph-panel middle 0.5"},
        {"beside a dock",
         "panel move ~.tree-panel ~.dock right; panel move ~.terminal-panel ~.dock left "
         "0.3; panel move ~.graph-panel ~.top bottom; panel move ~.graph-panel ~.dock "
         "middle"},
        {"into one of another kind, itself, or a name that is none",
         "panel move ~.tree-panel ~.graph-panel middle; panel move ~.tree-panel "
         "~.tree-panel left; panel move ~.tree-panel ~.tree-panel middle; panel move "
         "~.tree-panel ~.none left; panel move ~.none ~.tree-panel left; panel move "
         "~.tree-panel ~.graph-panel up; panel move ~.tree-panel ~.tree.folders left"},
        {"beside one hidden, and of one hidden",
         "panel hide ~.graph-panel; panel move ~.tree-panel ~.graph-panel left; panel "
         "move ~.graph-panel ~.terminal-panel right; panel hide ~.output-panel; panel "
         "move ~.tree-panel ~.output-panel bottom"},
        {"given what a panel holds",
         "panel move ~.tree.folders ~.terminal-panel right; panel move ~.output "
         "~.terminal.command-line left"},
        {"grabbed", "panel move grab ~.tree-panel; panel move grab ~.none"},
        {"a dock whose panel hides, beside the whole desk",
         "panel hide ~.output-panel; panel move ~.graph-panel ~.dock right; panel show "
         "~.output-panel"},
    };
    tell(rows, stories);
  });
  // A tab named goes alone, in front or not, into the middle, last, or beside; every tab
  // by the word for them; and what a person hid stays hidden as the panel beside it goes.
  bench.check("Docking.cpp/panel move, a tab named", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"a conversation into another terminal, and back",
         "param set ~.terminal.command-line chats 1,2,3; ai #2; panel move "
         "~.terminal-panel ~.terminal-panel right 2; panel move ~.terminal-panel "
         "~.terminal2-panel middle 1; panel move ~.terminal-panel ~.terminal2-panel "
         "middle 3; param set ~.terminal-panel.tabs order 2,terminal.command-line; panel "
         "move ~.terminal2-panel ~.terminal-panel middle 2"},
        {"the terminal's own among them",
         "param set ~.terminal.command-line chats 1,2; panel focus terminal; panel move "
         "~.terminal-panel ~.graph-panel bottom terminal.command-line; panel move "
         "~.terminal-panel ~.terminal2-panel middle terminal.command-line"},
        {"the terminal's own into another terminal, a conversation in front",
         "panel move ~.terminal-panel ~.terminal-panel right; param set "
         "~.terminal.command-line chats 1,2; ai #2; panel move ~.terminal-panel "
         "~.terminal2-panel middle terminal.command-line"},
        {"the last conversation beside another terminal",
         "panel move ~.terminal-panel ~.terminal-panel right; panel move "
         "~.terminal-panel "
         "~.terminal-panel right; param set ~.terminal2.command-line chats 5,6; panel "
         "move ~.terminal2-panel ~.terminal-panel middle all; panel move "
         "~.terminal-panel ~.terminal3-panel middle terminal2.command-line; panel move "
         "~.terminal-panel ~.terminal3-panel middle 5; panel move ~.terminal-panel "
         "~.terminal3-panel middle 6"},
        {"the only one, and every one",
         "panel move ~.terminal-panel ~.graph-panel bottom terminal.command-line; panel "
         "move ~.terminal-panel ~.terminal-panel right terminal.command-line; param set "
         "~.terminal.command-line chats 1; panel move ~.terminal-panel ~.tree-panel "
         "bottom all; panel move ~.terminal-panel ~.terminal-panel right all"},
        {"every one into another",
         "panel move ~.terminal-panel ~.terminal-panel right; param set "
         "~.terminal2.command-line chats 3,4; panel move ~.terminal2-panel "
         "~.terminal-panel middle all"},
        {"a file into another editor, and the last one",
         "files ~.editor.text a.cpp b.cpp c.cpp; panel move ~.editor-panel "
         "~.editor-panel right <cwd>/a.cpp; panel move ~.editor-panel ~.editor2-panel "
         "middle <cwd>/b.cpp; panel move ~.editor-panel ~.editor2-panel middle "
         "<cwd>/c.cpp"},
        {"a file with changes",
         "files ~.editor.text a.cpp b.cpp; changed ~.editor.text; panel move "
         "~.editor-panel ~.graph-panel left <cwd>/b.cpp"},
        {"a graph out of its stack, and in",
         "panel move ~.graph-panel ~.graph-panel middle; panel move ~.graph-panel "
         "~.graph-panel right graph.graph; panel move ~.graph2-panel ~.graph-panel "
         "middle graph.graph"},
        {"pins and views",
         "host wave; host spin; param set ~.projects holds wave,spin; param set ~.pins "
         "holds a.one,b.two; param set ~.pins shown a.one; param set ~.output shown "
         "second; panel move ~.output-panel ~.output-panel right b.two; panel move "
         "~.output-panel ~.output2-panel middle a.one; panel move ~.output-panel "
         "~.graph-panel left wave; panel move ~.output-panel ~.output3-panel middle "
         "spin; panel move ~.output3-panel ~.output2-panel middle spin; panel move "
         "~.output2-panel ~.output-panel middle a.one"},
        {"the last view, pins beside it",
         "host wave; param set ~.projects holds wave; param set ~.pins holds a.one; "
         "panel "
         "move ~.output-panel ~.graph-panel left wave"},
        {"the picture file open",
         "host wave; param set ~.projects holds wave; param set ~.preview-file file "
         "a.png; panel move ~.output-panel ~.graph-panel left "
         "desks.cli.preview-file; panel move ~.output-panel ~.graph-panel left "
         "cli.preview-file"},
        {"refused",
         "param set ~.terminal.command-line chats 1,2; panel move ~.terminal-panel "
         "~.graph-panel left 3; panel move ~.terminal-panel ~.graph-panel middle 1; "
         "panel move ~.terminal-panel ~.terminal-panel middle 1; panel move ~.none "
         "~.graph-panel left all; panel move ~.terminal-panel ~.tree-panel middle 0.5"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/what a person hid stays hidden", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"as the panel beside it merges into another",
         "panel move ~.terminal-panel ~.terminal-panel right; panel move "
         "~.terminal-panel ~.editor-panel bottom; panel hide ~.editor-panel; panel move "
         "~.terminal-panel ~.terminal2-panel middle all; panel show ~.editor-panel"},
        {"as it moves beside another",
         "panel hide ~.tree-panel; panel move ~.editor-panel ~.graph-panel right; panel "
         "show ~.tree-panel"},
        {"as a copy beside it closes",
         "panel move ~.graph-panel ~.graph-panel right; panel hide ~.graph-panel; panel "
         "close ~.graph2-panel; panel show ~.graph-panel"},
        {"but what a maximize hid comes back",
         "panel move ~.graph-panel ~.graph-panel right; panel maximize ~.graph2-panel; "
         "panel close ~.graph2-panel; panel maximize ~.graph-panel"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/a graph more", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"split off, maximized, hidden, shown and closed",
         "panel move ~.graph-panel ~.graph-panel right; panel maximize ~.graph2-panel; "
         "panel maximize ~.graph2-panel; panel hide ~.graph2-panel; panel show "
         "~.graph2-panel; panel close ~.graph2-panel"},
        {"split off at each side",
         "panel move ~.graph-panel ~.graph-panel left; panel move ~.graph-panel "
         "~.graph-panel top 0.4; panel move ~.graph2-panel ~.graph2-panel bottom; panel "
         "lines ~.graph-panel"},
        {"merged into its first, and out again",
         "panel move ~.graph-panel ~.graph-panel right; panel move ~.graph2-panel "
         "~.graph-panel middle; panel move ~.graph-panel ~.graph-panel right; panel hide "
         "~.graph2.graph"},
        {"a tab more, and gone by its mark",
         "panel move ~.graph-panel ~.graph-panel middle; panel move ~.graph-panel "
         "~.graph-panel middle; panel hide ~.graph2.graph; panel hide ~.graph3.graph; "
         "panel hide ~.graph.graph"},
        {"its first closed while a copy stays",
         "panel move ~.graph-panel ~.graph-panel right; panel close ~.graph-panel; panel "
         "close ~.graph-panel; panel show ~.graph-panel; panel maximize ~.graph-panel; "
         "panel close ~.graph2-panel; panel show ~.graph-panel"},
        {"its place taken as the first merges",
         "panel move ~.graph-panel ~.graph-panel right; panel move ~.graph-panel "
         "~.graph2-panel middle"},
        {"ten, and no more",
         "nine times panel move ~.graph-panel ~.graph-panel middle; panel move "
         "~.graph-panel ~.graph-panel middle"},
        {"closed in the frame it came",
         "panel move ~.graph-panel ~.graph-panel right; panel close ~.graph2.graph"},
        {"linked with the terminal, a copy with none",
         "param set ~.graph.graph linked terminal.command-line; panel move ~.graph-panel "
         "~.graph-panel right; panel close ~.graph2-panel"},
        {"its first closed, linked with the terminal",
         "param set ~.graph.graph linked terminal.command-line; panel move ~.graph-panel "
         "~.graph-panel right; panel close ~.graph-panel"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/a terminal more", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"split off, and closed",
         "panel move ~.terminal-panel ~.terminal-panel right; panel focus terminal; "
         "panel focus terminal; panel close ~.terminal2-panel"},
        {"merged into its first",
         "panel move ~.terminal-panel ~.terminal-panel right; panel move "
         "~.terminal2-panel ~.terminal-panel middle"},
        {"a tab more, a conversation",
         "panel move ~.terminal-panel ~.terminal-panel middle"},
        {"a conversation moved beside, and back",
         "param set ~.terminal.command-line chats 1,2; ai #1; panel move "
         "~.terminal-panel ~.terminal-panel right; panel lines ~.terminal-panel; panel "
         "move ~.terminal2-panel ~.terminal-panel middle"},
        {"its tab let go while conversations stay",
         "param set ~.terminal.command-line chats 1; panel hide ~.terminal.command-line; "
         "panel show ~.terminal.command-line; panel hide ~.terminal-panel"},
        {"its drafts go where its conversation goes",
         "param set ~.terminal.command-line chats 1,2; ai #1; panel move "
         "~.terminal-panel ~.terminal-panel right; draft ~.terminal2.command-line 1 "
         "words; panel move ~.terminal2-panel ~.terminal-panel middle"},
        {"its drafts go with it",
         "panel move ~.terminal-panel ~.terminal-panel right; draft "
         "~.terminal2.command-line 3 words; panel close ~.terminal2-panel"},
        {"the keys go round its conversations",
         "param set ~.terminal.command-line chats 1,2; panel focus terminal; panel focus "
         "terminal; ai #1; panel focus terminal; ai #2; panel focus terminal"},
        {"one of its conversations alone, which goes as its tab does",
         "param set ~.terminal.command-line chats 1,2; ai #1; panel move "
         "~.terminal-panel ~.terminal-panel right; param unset ~.terminal2.command-line "
         "chats"},
        {"merged with its own tab, the keys going round every tab, by its order too",
         "panel move ~.terminal-panel ~.terminal-panel right; param set "
         "~.terminal2.command-line chats 3; panel move ~.terminal2-panel "
         "~.terminal-panel middle; panel focus terminal; panel focus "
         "~.terminal.command-line; panel focus terminal; param set ~.terminal-panel.tabs "
         "order 3,terminal2.command-line; panel focus terminal; panel hide "
         "~.terminal2.command-line"},
        {"one more from a panel of two, and in too",
         "panel move ~.terminal-panel ~.terminal-panel right; panel move "
         "~.terminal2-panel ~.terminal-panel middle; panel move ~.terminal2 ~.terminal2 "
         "right; panel move ~.terminal2-panel ~.terminal-panel middle; panel move "
         "~.terminal-panel ~.terminal-panel right"},
        {"as many as have room for a prompt, and no more",
         "nine times panel move ~.terminal-panel ~.terminal-panel right; panel move "
         "~.terminal-panel ~.terminal-panel right"},
        {"merged the other way round",
         "panel move ~.terminal-panel ~.terminal-panel right; panel move "
         "~.terminal-panel ~.terminal2-panel middle"},
        {"closed, linked with the graph",
         "panel move ~.terminal-panel ~.terminal-panel right; param set ~.graph.graph "
         "linked terminal2.command-line; panel focus terminal; panel close "
         "~.terminal2-panel"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/panel close and back", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"each kind, and shown again",
         "panel close ~.tree-panel; panel show ~.tree-panel; panel close ~.editor-panel; "
         "panel show ~.editor-panel; panel close ~.graph-panel; panel show "
         "~.graph-panel; panel close ~.output-panel; panel show ~.output-panel; panel "
         "close ~.terminal-panel; panel show ~.terminal-panel"},
        {"two kinds, back as they went",
         "panel close ~.graph-panel; panel close ~.output-panel; panel show "
         "~.graph-panel; panel show ~.output-panel"},
        {"two kinds, back the other way round",
         "panel close ~.graph-panel; panel close ~.output-panel; panel show "
         "~.output-panel; panel show ~.graph-panel"},
        {"all but the last, which stays",
         "panel close ~.tree-panel; panel close ~.editor-panel; panel close "
         "~.graph-panel; panel close ~.output-panel; panel close ~.terminal-panel; panel "
         "focus editor; panel maximize ~.graph-panel"},
        {"one hidden before",
         "panel hide ~.terminal-panel; panel close ~.terminal-panel; panel show "
         "~.terminal-panel; panel hide ~.terminal-panel; panel show ~.terminal-panel"},
        {"one maximized",
         "panel maximize ~.graph-panel; panel close ~.graph-panel; panel show "
         "~.graph-panel"},
        {"its place taken while it was gone",
         "panel close ~.output-panel; panel move ~.tree-panel ~.graph-panel bottom; "
         "panel show ~.output-panel"},
        {"an editor holding changes",
         "files ~.editor.text a.txt b.txt; changed ~.editor.text; panel close "
         "~.editor-panel; panel close force ~.editor-panel; panel show ~.editor-panel"},
        {"a node, a kind, or a name that is none",
         "panel close ~.tree.folders; panel close tree; panel close ~.none; panel close "
         "~.output; panel close force ~.graph.graph"},
        {"a kind with a copy a move added",
         "files ~.editor.text a.txt b.txt; panel move ~.editor-panel ~.editor-panel "
         "right; panel close ~.editor-panel; panel show ~.editor-panel"},
        {"a kind with pins and a view moved out",
         "host wave; host spin; param set ~.projects holds wave,spin; panel move "
         "~.output-panel ~.output-panel right; param set ~.pins holds a.one; param set "
         "~.pins shown a.one; param set ~.output shown second; panel move ~.output-panel "
         "~.output-panel left; panel close ~.output-panel; panel show ~.output-panel"},
        {"its copy merged into its panel",
         "panel move ~.graph-panel ~.graph-panel middle; panel close ~.graph-panel; "
         "panel close ~.graph-panel"},
        {"its place taken by the panel beside it",
         "panel close ~.output-panel; panel move ~.graph-panel ~.editor-panel right; "
         "panel show ~.output-panel"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/panel focus, list and lines", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"each kind, hidden or not",
         "panel focus editor; panel focus graph; panel focus output; panel focus tree; "
         "panel focus terminal; panel hide ~.graph-panel; panel focus graph; panel focus "
         "none; panel focus ~.editor-panel; panel focus ~.editor.text; panel focus "
         "~.none"},
        {"round those of a kind",
         "panel move ~.graph-panel ~.graph-panel right; panel focus graph; panel focus "
         "graph; panel focus graph; panel list graph; panel list graph; panel list tree; "
         "panel list none"},
        {"the tabs of the panel with the keys, round both ends",
         "panel tab next; files ~.editor.text a.txt b.txt c.txt; panel focus editor; "
         "panel tab next; panel tab previous; panel focus tree; panel tab next; param "
         "set ~.terminal.command-line chats 1,2; panel focus terminal; panel tab next; "
         "panel tab next; panel tab next; panel tab previous; panel move ~.graph-panel "
         "~.graph-panel middle; panel focus graph; panel tab next; panel tab next"},
        {"the tabs of an output panel: views, a picture and pins",
         "host wave; host spin; param set ~.projects holds wave,spin; focus ~.projects; "
         "panel tab next; param set ~.preview-file file a.png; param set ~.output shown "
         "second; panel tab next; param set ~.pins holds a.one,b.two; param set ~.pins "
         "shown b.two; panel tab next; panel tab previous; param set ~.output shown "
         "first; panel tab previous"},
        {"lines of a panel with none beside, and of what is none",
         "panel lines ~.tree-panel; panel lines ~.tree.folders; panel lines ~.dock; "
         "panel lines ~.none"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/files of an editor", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"the one shown moved out, and back",
         "files ~.editor.text a.txt b.txt c.txt; panel move ~.editor-panel "
         "~.editor-panel right; panel move ~.editor-panel ~.editor-panel bottom; panel "
         "move ~.editor2-panel ~.editor-panel middle; panel move ~.editor3-panel "
         "~.editor-panel middle"},
        {"one with changes stays",
         "files ~.editor.text a.txt b.txt; changed ~.editor.text; panel move "
         "~.editor-panel ~.editor-panel right; panel move ~.editor-panel ~.graph-panel "
         "right"},
        {"the last file closed closes the panel a move added",
         "files ~.editor.text a.txt b.txt; panel move ~.editor-panel ~.editor-panel "
         "right; close <cwd>/b.txt; close <cwd>/a.txt; files ~.editor.text d.txt"},
        {"a file with no name yet, as its plus, and moved out",
         "panel move ~.editor-panel ~.editor-panel middle; tab new ~.editor.text; panel "
         "move ~.editor-panel ~.editor-panel right"},
        {"a copy closed hands its file on",
         "files ~.editor.text a.txt b.txt; panel move ~.editor-panel ~.editor-panel "
         "left; panel close ~.editor2-panel"},
        {"split holding none or one",
         "panel move ~.editor-panel ~.editor-panel right; files ~.editor.text a.txt; "
         "panel move ~.editor-panel ~.editor-panel right"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/pins and views of an output panel", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"a pin moved out, and back",
         "param set ~.pins holds a.one,b.two; param set ~.pins shown a.one; param set "
         "~.output shown second; panel move ~.output-panel ~.output-panel right; panel "
         "move ~.output2-panel ~.output-panel middle"},
        {"its one pin",
         "param set ~.pins holds a.one; param set ~.pins shown a.one; param set ~.output "
         "shown second; panel move ~.output-panel ~.output-panel right; panel move "
         "~.output-panel ~.output-panel bottom; panel hide ~.output2-panel; panel close "
         "~.output3-panel"},
        {"an empty one beside, and as a tab",
         "panel move ~.output-panel ~.output-panel left; panel move ~.output-panel "
         "~.output-panel middle; panel hide ~.output2; panel close ~.output2-panel"},
        {"a view moved out, and back",
         "host wave; host spin; param set ~.projects holds wave,spin; panel move "
         "~.output-panel ~.output-panel right; panel move ~.output2-panel ~.output-panel "
         "middle; panel move ~.output-panel ~.graph-panel left"},
        {"its last view gone",
         "host wave; param set ~.projects holds wave; param unset ~.projects holds"},
        {"its last pin gone, in a panel of its own",
         "param set ~.pins holds a.one; param set ~.pins shown a.one; param set ~.output "
         "shown second; panel move ~.output-panel ~.output-panel right; param unset "
         "~.output2 holds"},
        {"its last view gone, in a panel of its own",
         "host wave; host spin; param set ~.projects holds wave,spin; panel move "
         "~.output-panel ~.output-panel right; param unset ~.output2 holds"},
        {"a view moved on, out of a panel of its own",
         "host wave; host spin; param set ~.projects holds wave,spin; panel move "
         "~.output-panel ~.output-panel right; panel move ~.output2-panel ~.graph-panel "
         "left; panel hide ~.output2-panel; panel show ~.output2-panel; panel close "
         "~.output2-panel"},
        {"a pin moved on, out of a panel of its own",
         "param set ~.pins holds a.one,b.two; param set ~.pins shown a.one; param set "
         "~.output shown second; panel move ~.output-panel ~.output-panel right; panel "
         "move ~.output2-panel ~.graph-panel left; panel move ~.output2-panel "
         "~.output2-panel bottom"},
        {"a picture shown brings its panel back",
         "panel hide ~.output-panel; param set ~.preview-file file a.png; param unset "
         "~.preview-file file"},
        {"an empty one as a tab, which its mark takes",
         "panel move ~.output-panel ~.output-panel middle; panel hide ~.output2"},
        {"one pin split off from pins of their own",
         "param set ~.pins holds a.one; param set ~.pins shown a.one; param set ~.output "
         "shown second; panel move ~.output-panel ~.graph-panel left; panel move "
         "~.output2-panel ~.output2-panel bottom"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/the pointer", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"a seam dragged and let go",
         "point 640 100; press; point 400 100; point 700 100; release; param set "
         "~.top.split ratio 0.547"},
        {"a seam dragged to its end", "point 300 474; press; point 300 10; release"},
        {"a seam dragged as the room takes another size",
         "point 640 100; press; point 500 100; room 1000 600; point 400 100; release"},
        {"a strip pressed, and what its panel holds then",
         "point 700 25; press; panel move grab ~.graph.graph; release; panel move grab "
         "~.graph.graph; point 10 25; press; panel move grab ~.tree.folders; release"},
        {"a press while a list shows",
         "panel move ~.graph-panel ~.graph-panel right; point 300 25; panel list graph; "
         "point 300 40; press; release; panel list graph; point 900 600"},
        {"a button of its panels", "point 5 5; press; release"},
    };
    tell(rows, stories);
  });
  bench.check("Docking.cpp/desks beside each other", [](Rows &rows) {
    static constexpr Story stories[] = {
        {"moved to a side, and back into one panel",
         "host wave; panel move ide.room.desks2-panel ide.room.desks-panel middle; panel "
         "move ide.desks.wave ~ right; panel lines ~; panel lines ide.desks.wave; panel "
         "move ide.desks.wave ~ left 0.3; panel move ide.desks.wave ~ middle; panel "
         "lines ~; panel move ide.desks.wave ~ bottom"},
        {"one hidden, maximized and shown",
         "host wave; panel move ide.room.desks2-panel ide.room.desks-panel middle; panel "
         "move ide.desks.wave ~ right; panel hide ide.desks.wave; panel show "
         "ide.desks.wave; panel maximize ide.desks.wave; panel show ide.desks.wave; "
         "panel focus ide.desks.wave; panel close ide.desks.wave"},
        {"one whose project closes",
         "host wave; panel move ide.room.desks2-panel ide.room.desks-panel middle; panel "
         "move ide.desks.wave ~ right; node remove keep ide.desks.wave"},
        {"one whose project closes in the same panel",
         "host wave; panel move ide.room.desks2-panel ide.room.desks-panel middle; node "
         "remove keep ide.desks.wave"},
        {"its seam dragged",
         "host wave; panel move ide.room.desks2-panel ide.room.desks-panel middle; panel "
         "move ide.desks.wave ~ right; point 640 300; press; point 600 300; point 1270 "
         "300; release"},
        {"one grabbed by its tab",
         "host wave; panel move ide.room.desks2-panel ide.room.desks-panel middle; "
         "press; panel move grab ide.desks.wave; release; panel move grab "
         "ide.desks.wave"},
        {"three",
         "host wave; host spin; panel move ide.room.desks2-panel ide.room.desks-panel "
         "middle; panel move ide.room.desks3-panel ide.room.desks-panel middle; panel "
         "move ide.desks.wave ~ right; panel move ide.desks.spin ide.desks.wave bottom; "
         "panel lines ~; panel move ide.desks.spin ~ middle; panel move ide.desks.spin ~ "
         "middle; panel lines ide.desks.wave; panel hide ~; panel move ide.desks.spin "
         "ide.desks.wave middle; panel lines ide.desks.wave"},
    };
    static constexpr std::array<std::string_view, 2> projects{"wave", "spin"};
    tell(rows, stories, room_docking, projects);
  });
  bench.check("Places.h/held_under", [](Rows &rows) {
    const View view = desk();
    for (const std::string_view seat :
         {"ide.dock.split", "ide.top.split", "ide.editor-panel.bar", "ide.none.bar"}) {
      std::vector<std::string> held;
      ::held_under(view, {std::string(seat), std::string(::area_port)}, held);
      rows.row(std::format("under {}: {}", seat, said(held)));
    }
    // A room that goes to two nodes names the innermost node holding both, and none
    // where no node holds both.
    for (const auto &[first, second] : {std::pair<std::string_view, std::string_view>{
                                            "ide.desk.left", "ide.desk.right"},
                                        {"ide.desk.left", "ide.tree"},
                                        {"ide.tree", "other.tree"},
                                        {"left", "right"}}) {
      std::vector<std::string> held;
      ::held_in(view,
                {.area = {{std::string(first), std::string(::area_port)},
                          {std::string(second), std::string(::area_port)}}},
                held);
      rows.row(
          std::format("a room to {} and {} is held as {}", first, second, said(held)));
    }
  });
}

} // namespace VP::bench
