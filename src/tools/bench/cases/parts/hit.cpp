#include "hit/Hit.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The library's parts/hit: the Rect under the pointer, and a press there sends the
// command of the Item shown in it, or its close command on its close mark; the pointer
// coming onto an Item not current sends its hover; an Item dragged onto another of the
// same move sends its move with the other's last word, and one pulled off them all its
// grab, once; a right press sends its menu; with twice=maximize, a double click's second
// press on an Item, but on its close mark, maximizes the panel the hit is in. A press
// goes through the terminal's type, where one is registered, at the cook after the press,
// unless typed=no, which sends it at once.

namespace VP::bench {

namespace {

using Params = std::vector<std::pair<std::string, std::string>>;

Event pointer(glm::vec2 at) {
  return {.kind = Event::Kind::pointer, .at = at};
}
Event button(std::string name, bool down, std::uint32_t presses = 1) {
  return {.kind = Event::Kind::button,
          .down = down,
          .name = std::move(name),
          .presses = down ? presses : 0};
}

// Four tabs in a row, 20 high: a, with a close mark, a move, a menu and a hover, 0 to 50;
// b current, 50 to 100; c, with no command and another kind of move, 100 to 150; d, drawn
// over c's last 10 pixels, 140 to 160.
struct Framed {
  Running<Hit> node;
  FakeInput input;
  FakeCommands commands;

  explicit Framed(Params params, std::string name = {}) : node(std::move(params)) {
    if (!name.empty())
      node.bind.node_name = std::move(name);
    node.bound();
    node.cook.input_port = &input;
    node.cook.command_port = &commands;
    node.port<VP_VIEW::Items>("items") = {{.label = "a",
                                           .command = "open a",
                                           .close = "close a",
                                           .move = "tab move a",
                                           .menu = "menu a",
                                           .hover = "peek a"},
                                          {.label = "b",
                                           .command = "open b",
                                           .current = true,
                                           .move = "tab move b",
                                           .hover = "peek b"},
                                          {.label = "c", .move = "other move c"},
                                          {.label = "d", .command = "open d"}};
    node.port<VP_VIEW::Rects>("rects") = {{.offset = {0, 0}, .extent = {50, 20}},
                                          {.offset = {50, 0}, .extent = {50, 20}},
                                          {.offset = {100, 0}, .extent = {50, 20}},
                                          {.offset = {140, 0}, .extent = {20, 20}}};
    node.port<VP_VIEW::Rects>("marks") = {{.offset = {35, 5}, .extent = {10, 10}}};
  }
  // What a frame of these events sent, and the next frame, with none, where it sent any:
  // a press's line runs at the cook after the press, where typed.
  std::string cooked(std::vector<Event> events, Rows &rows) {
    input.given = std::move(events);
    commands.sent.clear();
    std::vector<std::string> sent;
    try {
      node.cooked();
      sent = std::exchange(commands.sent, {});
      input.given.clear();
      node.cooked();
    } catch (...) {
      return thrown();
    }
    std::string said = "sent " + show(sent, rows.names());
    if (!commands.sent.empty())
      said += ", the next frame " + show(commands.sent, rows.names());
    return said;
  }
};

} // namespace

void cases(Bench &bench) {
  bench.check("Hit.cpp/Hit::bind", [](Rows &rows) {
    for (const std::string_view typed : {"yes", "no", "maybe", ""}) {
      Running<Hit> node({{"typed", std::string(typed)}});
      std::string said;
      try {
        node.bound();
        said = show(node.bind.asked, rows.names());
      } catch (...) {
        said = thrown();
      }
      rows.row(std::format("typed {} -> {}", typed, said));
    }
  });

  // The pointer over the tabs, presses, a close mark, drags, right presses and the tab
  // drawn over another, with a terminal's type registered; a drag of 8 pixels, the most
  // that is still a press, and the current tab, past the one close mark, pressed.
  bench.check("Hit.cpp/Hit::cook", [](Rows &rows) {
    Framed frame({{"typed", "yes"}});
    frame.commands.listed = {"type <line>", "node add <name>"};
    const auto step = [&](std::vector<Event> events, std::string_view what) {
      rows.row(std::format("{} -> {}", what, frame.cooked(std::move(events), rows)));
    };
    const auto left = [](bool down) { return button("left", down); };
    step({pointer({10, 10})}, "onto a");
    step({pointer({12, 10})}, "on a still");
    step({pointer({60, 10})}, "onto b, current");
    step({pointer({300, 300})}, "onto nothing");
    step({pointer({10, 10})}, "onto a again");
    step({left(true), left(false)}, "a pressed and let go");
    step({pointer({40, 10}), left(true), left(false)}, "a's close mark pressed");
    step({pointer({10, 10}), left(true), pointer({60, 10}), left(false)},
         "a dragged onto b");
    step({pointer({10, 10}), left(true), pointer({120, 10}), left(false)},
         "a dragged onto c, another kind of move");
    step({pointer({10, 10}), left(true), pointer({15, 10}), left(false)},
         "a pressed and moved 5 pixels");
    step({left(false)}, "let go with nothing pressed");
    step({pointer({10, 10}), button("right", true)}, "a pressed right");
    step({pointer({60, 10}), button("right", true)}, "b pressed right, no menu");
    step({pointer({145, 10}), left(true), left(false)}, "where d is drawn over c");
    step({pointer({110, 10}), left(true), left(false)}, "c, with no command");
    step({pointer({300, 300}), left(true), left(false)}, "nothing pressed");
    step({pointer({46, 10}), left(true), pointer({54, 10}), left(false)},
         "a pressed and moved 8 pixels onto b");
    step({left(true), left(false)}, "b pressed, current");
  });

  // A double click's presses in a row, the second and a third, on a tab and on its close
  // mark, as a person closing tab after tab at one place: with twice=maximize in a panel,
  // only the second press on the tab itself maximizes the panel; with twice=none none
  // does; and twice of another word is refused. typed=no, so each line goes at once.
  bench.check("Hit.cpp/Hit::press, a double click", [](Rows &rows) {
    for (const std::string_view twice : {"maximize", "none", "half"}) {
      std::optional<Framed> frame;
      try {
        frame.emplace(Params{{"typed", "no"}, {"twice", std::string(twice)}},
                      "ide.desks.cli.graph-panel.hit");
      } catch (...) {
        rows.row(std::format("twice {} -> {}", twice, thrown()));
        continue;
      }
      for (const auto &[x, what] : std::vector<std::pair<float, std::string_view>>{
               {10.0f, "a"}, {40.0f, "a's close mark"}})
        for (const std::uint32_t presses : {1u, 2u, 3u})
          rows.row(std::format("twice {}, {} pressed, presses {} -> {}",
                               twice,
                               what,
                               presses,
                               frame->cooked({pointer({x, 10.0f}),
                                              button("left", true, presses),
                                              button("left", false)},
                                             rows)));
    }
  });

  // hold=yes, as a list dropped over panels: held at each cook its Rects show, not once
  // they are gone; hold=no never.
  bench.check("Hit.cpp/Hit::cook, holding the pointer", [](Rows &rows) {
    for (const std::string_view hold : {"yes", "no"}) {
      Framed frame({{"typed", "yes"}, {"hold", std::string(hold)}});
      frame.node.cooked();
      const std::size_t shown = frame.node.cook.held;
      frame.node.port<VP_VIEW::Rects>("rects").clear();
      frame.node.cooked();
      rows.row(
          std::format("hold {} -> held {} while its Rects show, {} once they are gone",
                      hold,
                      shown,
                      frame.node.cook.held - shown));
    }
  });

  // The tabs changed while the button is down, as a press on a close mark closes its
  // tab the frame after: c's close mark pressed, the strip then without c, the pointer
  // dragged onto a and let go; c itself pressed, then the same; and both of d, the last
  // tab, which leaves none where it was.
  bench.check("Hit.cpp/Hit::release, the Items changed under a press", [](Rows &rows) {
    for (const std::size_t gone : {std::size_t{2}, std::size_t{3}})
      for (const bool on_mark : {true, false}) {
        Framed frame({{"typed", "no"}});
        VP_VIEW::Items &items = frame.node.port<VP_VIEW::Items>("items");
        VP_VIEW::Rects &rects = frame.node.port<VP_VIEW::Rects>("rects");
        items = {{.label = "a", .move = "tab move a"},
                 {.label = "b", .move = "tab move b"},
                 {.label = "c", .close = "close c", .move = "tab move c"},
                 {.label = "d", .close = "close d", .move = "tab move d"}};
        rects = {{.offset = {0, 0}, .extent = {50, 20}},
                 {.offset = {50, 0}, .extent = {50, 20}},
                 {.offset = {100, 0}, .extent = {50, 20}},
                 {.offset = {150, 0}, .extent = {50, 20}}};
        frame.node.port<VP_VIEW::Rects>("marks") = {
            {},
            {},
            {.offset = {135, 5}, .extent = {10, 10}},
            {.offset = {185, 5}, .extent = {10, 10}}};
        const float left = 50.0f * static_cast<float>(gone);
        const std::string pressed = frame.cooked(
            {pointer({left + (on_mark ? 40.0f : 10.0f), 10.0f}), button("left", true)},
            rows);
        const std::string label = items[gone].label;
        items.erase(std::next(items.begin(), static_cast<std::ptrdiff_t>(gone)));
        rects.pop_back();
        rows.row(
            std::format("{}{} pressed -> {}; {} gone, dragged onto a and let go -> {}",
                        label,
                        on_mark ? "'s close mark" : "",
                        pressed,
                        label,
                        frame.cooked({pointer({10, 10}), button("left", false)}, rows)));
      }
  });

  // A tab with a grab, as a project tab gives its desk to a docking: pressed, dragged
  // over another tab, which sends nothing, pulled off them all past 8 pixels, which sends
  // its grab, and on further, which sends it no more; pulled off 7 pixels, then on; its
  // close mark pulled off; a tab with no grab pulled off; and a tab let go before the
  // pointer leaves the strip. typed=no, so a press's line is sent at once, in its frame.
  bench.check("Hit.cpp/Hit::drag_out", [](Rows &rows) {
    Framed frame({{"typed", "no"}});
    frame.node.port<VP_VIEW::Items>("items")[0].grab = "desk grab a";
    const auto step = [&](std::vector<Event> events, std::string_view what) {
      rows.row(std::format("{} -> {}", what, frame.cooked(std::move(events), rows)));
    };
    const auto left = [](bool down) { return button("left", down); };
    step({pointer({10, 10}), left(true)}, "a pressed");
    step({pointer({60, 10})}, "dragged onto b");
    step({pointer({60, 40})}, "pulled off every tab");
    step({pointer({60, 80})}, "on further, off them still");
    step({left(false)}, "let go off them");
    step({pointer({10, 15}), left(true), pointer({10, 22})},
         "a pressed and pulled off the strip 7 pixels");
    step({pointer({10, 30})}, "on to 15 pixels from the press");
    step({pointer({10, 32})}, "on to 17 pixels from the press");
    step({left(false)}, "let go");
    step({pointer({40, 10}), left(true), pointer({40, 40}), left(false)},
         "a's close mark pressed and pulled off");
    step({pointer({60, 10}), left(true), pointer({60, 40}), left(false)},
         "b, with no grab, pressed and pulled off");
    step({pointer({10, 10}), left(true), left(false), pointer({10, 40})},
         "a pressed and let go, then the pointer off the strip");
  });

  // Where a press goes: through type with a terminal's registered; with none, as typed,
  // addressed to the current view; with typed=no, as it is, which asks the port for no
  // usages.
  bench.check("Hit.cpp/Hit::send", [](Rows &rows) {
    for (const auto &[typed, listed] :
         std::vector<std::pair<std::string, std::vector<std::string>>>{
             {"yes", {"type <line>"}}, {"yes", {"types <line>"}}, {"yes", {}}}) {
      Framed frame({{"typed", typed}});
      frame.commands.listed = listed;
      frame.commands.now = "game";
      rows.row(
          std::format("typed {}, usages {} -> {}",
                      typed,
                      show(listed, rows.names()),
                      frame.cooked({pointer({10, 10}), button("left", true)}, rows)));
    }
    Framed frame({{"typed", "no"}});
    rows.row("typed no, no usages listed -> " +
             frame.cooked({pointer({10, 10}), button("left", true)}, rows));
  });
}

} // namespace VP::bench
