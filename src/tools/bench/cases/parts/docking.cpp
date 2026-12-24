#include "docking/Docking.cpp"

// A second part in this one file, for the claim that the docking reads a bar's params as
// the bar does: its entry takes a name of its own, as the bench gives one a case.
#undef VP_MODULE_ENTRY
#define VP_MODULE_ENTRY vp_bench_part_bar
#include "bar/Bar.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/docking, what it reads of a view (Docks.h, Places.h): which dock's
// split seats a node, what a panel and a stack's half hold, which panel holds a node,
// where a panel's marks lie, and the words a line's share and a panel's kind are read
// from. The desk below is three panels in two docks, the editor's panel holding a stack
// of an editor and a graph; its commands and its seats have no case yet.
// The list of a kind's panels (List.h) is asked by stories of its own.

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
  bench.sweep("Docks.h/short_name", ::short_name, domain::NodePath{});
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
  bench.sweep("Places.h/set_line",
              ::set_line,
              domain::NodePath{},
              domain::Name{},
              domain::Word{});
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
