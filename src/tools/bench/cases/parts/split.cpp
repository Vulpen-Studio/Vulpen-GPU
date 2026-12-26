#include "split/Split.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"
#include "tools/bench/Worlds.h"

#include <exception>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/split: the Rect its area gives, divided in two along its axis, the
// first taking its ratio of what the seam leaves. A press on the seam grabs it, both
// Rects follow the pointer, and letting go sends param set, so a replay puts the seam
// back. Its rects upload draws the ground and the seam, lit while grabbed or under the
// pointer. In a desk it counts its ratio in the desk's room, its whole, so a drag moves
// its seam alone and stops a cell short of the nearest seam inside either half (F-366).

namespace VP::bench {

namespace domain {
// The axis param as a manifest gives it.
struct AxisWord {};
// The ratio param as a manifest gives it.
struct RatioWord {};
} // namespace domain

template <> struct Gen<domain::AxisWord> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"x", "y", "", "z", "X"};
  }
  static std::string random(Random &random) {
    const std::vector<std::string> all = edges();
    return all[random.below(all.size())];
  }
};

template <> struct Gen<domain::RatioWord> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"0", "0.5", "1", "0.25", "-0.1", "1.5", "nan", "x", ""};
  }
  static std::string random(Random &random) {
    return std::format("{:.3f}", static_cast<double>(random.below(1001)) / 1000.0);
  }
};

namespace {

using Params = std::vector<std::pair<std::string, std::string>>;

// A frame with the input and the commands it is handed.
struct Framed {
  Running<Split> node;
  FakeInput input;
  FakeCommands commands;

  explicit Framed(Params params) : node(std::move(params)) {
    node.cook.input_port = &input;
    node.cook.command_port = &commands;
  }
  // The rects the frame drew, as the upload holds them.
  std::vector<VP_VIEW::Rect> rects() {
    const std::span<const std::byte> bytes =
        std::span(node.cook.written[0]).first(node.cook.used[0] * sizeof(VP_VIEW::Rect));
    const auto *first = reinterpret_cast<const VP_VIEW::Rect *>(bytes.data());
    return {first, first + node.cook.used[0]};
  }
};

// A desk's top split as docks.log seats it, each recipe unfolded as the view runs it:
// the tree beside the editor in its first half, a split along x at the ratio given, and
// the graph over the output in its second, along y; the room comes to its whole, a font
// to its font.
View desk_top(const std::string &tree) {
  using worlds::connection;
  using worlds::node;
  View made{.name = "ide"};
  made.nodes = {node("top.split", {{"axis", "x"}, {"ratio", "0.5"}}),
                node("left.split", {{"axis", "x"}, {"ratio", tree}}),
                node("side.split", {{"axis", "y"}, {"ratio", "0.325"}})};
  made.connections = {
      connection("left", "top.split.first", {"left.split.area"}),
      connection("side", "top.split.second", {"side.split.area"}),
      connection("tree", "left.split.first", {"tree-panel.bar.area"}),
      connection("editor", "left.split.second", {"editor-panel.bar.area"}),
      connection("graph", "side.split.first", {"graph-panel.bar.area"}),
      connection("output", "side.split.second", {"output-panel.bar.area"}),
      connection("whole",
                 "whole.first",
                 {"top.split.whole", "left.split.whole", "side.split.whole"}),
      connection("metrics", "font.metrics", {"top.split.font"})};
  return made;
}

Event pointer_at(glm::vec2 at) {
  return Event{.kind = Event::Kind::pointer, .at = at};
}

Event left_button(bool down) {
  return Event{.kind = Event::Kind::button, .down = down, .name = "left"};
}

Event window_focus(bool gained) {
  return Event{.kind = Event::Kind::focus, .down = gained};
}

// A desk's top split at 0.5 in a room of 1280 by 696 below a menubar, a cell 8 by 16,
// the tree's seam at the ratio given: after each step's events, its two Rects and what
// it sent.
void desk_steps(Rows &rows,
                const std::string &tree,
                const std::vector<std::pair<std::vector<Event>, std::string>> &steps) {
  Framed frame({{"axis", "x"}, {"ratio", "0.5"}});
  frame.node.bind.node_name = "top.split";
  frame.node.bind.in_view = desk_top(tree);
  frame.node.bound();
  const VP_VIEW::Rect room{.offset = {0, 24}, .extent = {1280, 696}};
  frame.node.port<VP_VIEW::Rect>("whole") = room;
  frame.node.port<VP_VIEW::Rect>("area") = halves(room, 1, 0.65f).first;
  frame.node.port<VP_VIEW::Metrics>("font").font.cell = {8, 16};
  for (const auto &[events, what] : steps) {
    frame.input.given = events;
    frame.commands.sent.clear();
    frame.node.cooked();
    rows.row(std::format("{} -> first {}, second {}, sent {}",
                         what,
                         show(frame.node.port<VP_VIEW::Rect>("first"), rows.names()),
                         show(frame.node.port<VP_VIEW::Rect>("second"), rows.names()),
                         show(frame.commands.sent, rows.names())));
  }
}

// The two Rects after a frame with no events.
std::pair<VP_VIEW::Rect, VP_VIEW::Rect>
split(const std::string &axis, const std::string &ratio, const VP_VIEW::Rect &area) {
  Framed frame({{"axis", axis}, {"ratio", ratio}});
  frame.node.bound();
  frame.node.port<VP_VIEW::Rect>("area") = area;
  frame.node.cooked();
  return {frame.node.port<VP_VIEW::Rect>("first"),
          frame.node.port<VP_VIEW::Rect>("second")};
}

} // namespace

void cases(Bench &bench) {
  bench.check("Split.cpp/Split::bind", [](Rows &rows) {
    Running<Split> node({{"axis", "x"}, {"ratio", "0.5"}});
    node.bound();
    rows.row(show(node.bind.asked, rows.names()));
  });
  bench.sweep("Split.cpp/Split::cook",
              split,
              domain::AxisWord{},
              domain::RatioWord{},
              domain::Type{});

  // At 0.3, hiding neither half, each, and one by a word it does not take: the other gets
  // the whole area, with no seam to press.
  bench.check("Split.cpp/Split::cook", [](Rows &rows) {
    for (const std::string hides : {"none", "first", "second", "third"}) {
      Framed frame({{"axis", "x"}, {"ratio", "0.3"}, {"hides", hides}});
      frame.node.port<VP_VIEW::Rect>("area") = {.offset = {0, 0}, .extent = {100, 50}};
      try {
        frame.node.bound();
        frame.node.cooked();
        rows.row(std::format("hiding {} -> first {}, second {}, rects {}",
                             hides,
                             show(frame.node.port<VP_VIEW::Rect>("first"), rows.names()),
                             show(frame.node.port<VP_VIEW::Rect>("second"), rows.names()),
                             show(frame.rects(), rows.names())));
      } catch (const std::exception &refused) {
        rows.row(std::format("hiding {} -> refused: {}", hides, refused.what()));
      }
    }
  });

  // An area of 100 by 50 split at half: the rects drawn; the pointer over the seam lights
  // it; a press there grabs it, the Rects follow the pointer, and letting go sends param
  // set once; the pointer moved after moves nothing.
  bench.check("Split.cpp/Split::follow", [](Rows &rows) {
    Framed frame({{"axis", "x"}, {"ratio", "0.5"}});
    frame.node.bound();
    frame.node.port<VP_VIEW::Rect>("area") = {.offset = {0, 0}, .extent = {100, 50}};
    const auto step = [&](std::vector<Event> events, std::string_view what) {
      frame.input.given = std::move(events);
      frame.commands.sent.clear();
      frame.node.cooked();
      const std::vector<VP_VIEW::Rect> drawn = frame.rects();
      rows.row(std::format("{} -> first {}, second {}, rects {}, seam {}, sent {}",
                           what,
                           show(frame.node.port<VP_VIEW::Rect>("first"), rows.names()),
                           show(frame.node.port<VP_VIEW::Rect>("second"), rows.names()),
                           show(drawn, rows.names()),
                           VP_VIEW::role_names.at(drawn.at(1).role),
                           show(frame.commands.sent, rows.names())));
    };
    const auto pointer = [](glm::vec2 at) {
      return Event{.kind = Event::Kind::pointer, .at = at};
    };
    const auto left = [](bool down) {
      return Event{.kind = Event::Kind::button, .down = down, .name = "left"};
    };
    step({}, "no events");
    const VP_VIEW::Rect seam = frame.rects().at(1);
    const glm::vec2 on_seam = glm::vec2(seam.offset) + glm::vec2(seam.extent) / 2.0f;
    step({pointer(on_seam)}, "the pointer over the seam");
    step({left(true)}, "pressed there");
    step({pointer({25, 25})}, "dragged to x 25");
    step({left(false)}, "let go");
    step({pointer({80, 25})}, "the pointer moved after");
    step({pointer({90, 25}), left(true), pointer({10, 25})},
         "pressed off the seam and moved");
  });

  // A desk's top split in a room of 1280 by 696 below a menubar, a cell 8 by 16: its
  // seam dragged far left stops a cell past the tree's seam, which stays at 160, and
  // far right a cell short of the room's edge; letting go sends the ratio once.
  bench.check("Split.cpp/Split::follow", [](Rows &rows) {
    desk_steps(rows,
               "0.125",
               {{{}, "no events"},
                {{pointer_at({640, 200}), left_button(true), pointer_at({20, 200})},
                 "pressed and dragged to x 20"},
                {{left_button(false)}, "let go"},
                {{pointer_at({174, 200}), left_button(true), pointer_at({1275, 200})},
                 "pressed again and dragged to x 1275"},
                {{left_button(false)}, "let go"}});
  });

  // The window losing the focus while the seam is held, as a switch to another program
  // does: the seam goes back where it was, nothing is sent, and the pointer moves it no
  // more till the next press.
  bench.check("Split.cpp/Split::follow", [](Rows &rows) {
    desk_steps(rows,
               "0.125",
               {{{pointer_at({640, 200}), left_button(true), pointer_at({400, 200})},
                 "pressed and dragged to x 400"},
                {{window_focus(false)}, "the window's focus lost"},
                {{window_focus(true), pointer_at({300, 200})}, "back, moved to x 300"},
                {{left_button(false)}, "let go"},
                {{window_focus(false)}, "the focus lost with nothing held"}});
  });

  // The tree's seam past the top's, at 0.6, as a typed ratio leaves it, the editor
  // showing none: a drag away leaves the seam where it is, one toward room moves it, and
  // one back stops it a cell past the tree's seam, from the ratio the drag gave it
  // (F-366).
  bench.check("Split.cpp/Split::follow", [](Rows &rows) {
    desk_steps(
        rows,
        "0.6",
        {{{}, "the tree's seam past it, no events"},
         {{pointer_at({640, 200}), left_button(true), pointer_at({300, 200})},
          "the tree's seam past it, pressed and dragged away to x 300"},
         {{pointer_at({900, 200})}, "the tree's seam past it, dragged to x 900"},
         {{pointer_at({600, 200})}, "the tree's seam past it, dragged back to x 600"},
         {{left_button(false)}, "the tree's seam past it, let go"}});
  });
}

} // namespace VP::bench
