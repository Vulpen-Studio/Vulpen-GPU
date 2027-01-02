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

// The library's ide/hit: the Rect under the pointer, and a press there sends the
// command of the Item shown in it, or its close command on its close mark; the pointer
// coming onto an Item not current sends its hover; handed their strip, one dragged along
// it goes where it is let go, by its move and the last word of the one whose place it
// takes, or, with a key, by the order of the list that shows them, as one goes that comes
// to the strip where something dragged there was let go; one pulled off them all sends
// its grab, once, and a panel's tab off its strip the line giving a docking that tab; a
// right press sends its menu; with twice=maximize, a double click's
// second press on an Item, but on its close mark, maximizes the panel the hit is in. A
// press goes through the terminal's type, where one is registered, at the cook after the
// press, unless typed=no, which sends it at once.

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
// over c's last 10 pixels, 140 to 160; in a strip 200 wide, which a list named tabs lays
// out.
struct Framed {
  Running<Hit> node;
  FakeInput input;
  FakeCommands commands;

  // over: whether the Rects of what is drawn over them all come over a wire.
  explicit Framed(Params params, std::string name = {}, bool over = false)
      : node(std::move(params)) {
    if (!name.empty())
      node.bind.node_name = std::move(name);
    const std::string &hit = node.bind.node_name;
    node.bind.view_named = "ide";
    node.bind.in_view.nodes = {{.name = "tabs"}, {.name = hit}};
    node.bind.in_view.connections = {
        {.name = "strip", .from = {"bar", "strip"}, .to = {{hit, "strip"}}},
        {.name = "shown", .from = {"tabs", "shown"}, .to = {{hit, "rects"}}}};
    if (over)
      node.bind.in_view.connections.push_back(
          {.name = "over", .from = {"third", "over"}, .to = {{hit, "over"}}});
    node.bound();
    node.cook.in_view = &node.bind.in_view;
    node.port<VP_VIEW::Rect>("strip") = {.offset = {0, 0}, .extent = {200, 20}};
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
         "a dragged onto b, not past its middle");
    step({pointer({10, 10}), left(true), pointer({80, 10}), left(false)},
         "a dragged past b's middle");
    step({pointer({80, 10}), left(true), pointer({10, 10}), left(false)},
         "b dragged before a");
    step({pointer({10, 10}), left(true), pointer({80, 40}), left(false)},
         "a dragged past b's middle and off the strip");
    step({pointer({10, 10}), left(true), pointer({80, 10})}, "a dragged past b's middle");
    step({{.kind = Event::Kind::focus}, left(false)},
         "and the window's focus lost before it was let go");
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

  // Where a Rect drawn over them all holds the pointer, as a menu's third column opened
  // over its first, none of them answers it, hovered or pressed; beside it each does.
  bench.check("Hit.cpp/Hit::under, something drawn over them", [](Rows &rows) {
    Framed frame({{"typed", "no"}}, {}, true);
    const auto step = [&](std::vector<Event> events, std::string_view what) {
      rows.row(std::format("{} -> {}", what, frame.cooked(std::move(events), rows)));
    };
    step({pointer({10, 10})}, "1. onto a, nothing over it");
    frame.node.port<VP_VIEW::Rects>("over") = {{.offset = {30, 0}, .extent = {50, 20}}};
    step({pointer({300, 300})}, "2. onto nothing");
    step({pointer({25, 10})}, "3. onto a, beside what is over it");
    step({pointer({32, 10}), button("left", true), button("left", false)},
         "4. a pressed where it is covered");
    step({pointer({70, 10}), button("left", true), button("left", false)},
         "5. b pressed where it is covered");
    step({pointer({90, 10}), button("left", true), button("left", false)},
         "6. b pressed beside it");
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

  // Presses in a row where the first one's line moved the tabs along, so the second is on
  // another tab or on a close mark that came under the pointer: in a panel neither
  // maximizes, nor closes what nobody pressed; and a button at the strip's end, as the
  // graph's link, sends its own line at each press. typed=no, so each line goes at once.
  bench.check("Hit.cpp/Hit::press, the tabs moved between", [](Rows &rows) {
    struct Press {
      float x;
      std::string_view on;
    };
    constexpr Press a{10.0f, "a"}, mark{40.0f, "a's close mark"}, b{60.0f, "b"},
        blank{180.0f, "no tab"}, end{155.0f, "the button at the end"};
    for (const std::string_view twice : {"maximize", "none"})
      for (const auto &[first, second] : {std::pair(a, b),
                                          std::pair(a, mark),
                                          std::pair(mark, a),
                                          std::pair(mark, b),
                                          std::pair(mark, mark),
                                          std::pair(blank, a),
                                          std::pair(end, end),
                                          std::pair(a, end)}) {
        Framed frame(Params{{"typed", "no"}, {"twice", std::string(twice)}},
                     "ide.desks.cli.graph-panel.hit");
        frame.node.port<VP_VIEW::Items>("items").back().end = true;
        std::string said;
        for (const auto &[press, presses] :
             {std::pair(first, 1u), std::pair(second, 2u), std::pair(second, 3u)})
          said += std::format("{} {}",
                              said.empty() ? "" : ";",
                              frame.cooked({pointer({press.x, 10.0f}),
                                            button("left", true, presses),
                                            button("left", false)},
                                           rows));
        rows.row(std::format(
            "twice {}, on {}, then twice on {} ->{}", twice, first.on, second.on, said));
      }
  });

  // As once the word pressed twice went, as a mark whose press lets go of what it marks:
  // the second press is on the word before it, of the same tab, and maximizes nothing.
  bench.check("Hit.cpp/Hit::press, a word that goes", [](Rows &rows) {
    for (const bool goes : {true, false}) {
      Framed frame(Params{{"typed", "no"}, {"twice", "maximize"}},
                   "ide.desks.cli.graph-panel.hit");
      VP_VIEW::Items &items = frame.node.port<VP_VIEW::Items>("items");
      VP_VIEW::Rects &rects = frame.node.port<VP_VIEW::Rects>("rects");
      items[1] = {.label = " <> b", .command = "part a", .joined = true};
      const auto pressed = [&](std::uint32_t presses) {
        return frame.cooked({pointer({60.0f, 10.0f}),
                             button("left", true, presses),
                             button("left", false)},
                            rows);
      };
      std::string said = pressed(1);
      if (goes) {
        items.erase(items.begin() + 1);
        rects.erase(rects.begin() + 1);
        rects.front().extent.x = 70;
      }
      said += "; " + pressed(2);
      rows.row(std::format("the word {} -> {}", goes ? "goes" : "stays", said));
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

  // Tabs with keys, 50 wide each: each dragged to every place among them, two words that
  // are one tab among them and one that stays at the end; then an order a person gave,
  // one it names that is gone, and one it names not.
  bench.check("Hit.cpp/Hit::release, tabs in an order", [](Rows &rows) {
    for (const std::string_view order : {"", "c,a", "gone,b"}) {
      Framed frame({{"typed", "no"}});
      if (!order.empty())
        frame.node.bind.in_view.nodes[0].params = {{"order", std::string(order)}};
      frame.node.port<VP_VIEW::Items>("items") = {
          {.label = "a", .key = "a"},
          {.label = "b", .key = "b"},
          {.label = "/b", .joined = true},
          {.label = "c", .key = "c"},
          {.label = "end", .end = true, .key = "end"}};
      VP_VIEW::Rects &rects = frame.node.port<VP_VIEW::Rects>("rects");
      rects.clear();
      for (std::int32_t at = 0; at < 5; ++at)
        rects.push_back({.offset = {40 * at, 0}, .extent = {40, 20}});
      frame.node.port<VP_VIEW::Rects>("marks").clear();
      for (const float from : {10.0f, 90.0f, 130.0f, 170.0f})
        for (const float to : {5.0f, 70.0f, 115.0f, 155.0f, 195.0f})
          rows.row(std::format("order \"{}\", from {} to {} -> {}",
                               order,
                               from,
                               to,
                               frame.cooked({pointer({from, 10}),
                                             button("left", true),
                                             pointer({to, 10}),
                                             button("left", false)},
                                            rows)));
    }
  });

  // Something dragged from elsewhere let go over the strip, and the tabs that come with
  // the frames after: one, two, one that stands there already, one with no key, and one
  // too late.
  bench.check("Hit.cpp/Hit::take_in", [](Rows &rows) {
    for (const float at : {5.0f, 60.0f, 195.0f, 300.0f})
      for (const auto &[comes, late] :
           std::vector<std::pair<std::vector<std::string>, std::size_t>>{
               {{"c"}, 1}, {{"c", "d"}, 2}, {{}, 1}, {{""}, 1}, {{"c"}, 4}}) {
        Framed frame({{"typed", "no"}});
        VP_VIEW::Items &items = frame.node.port<VP_VIEW::Items>("items");
        VP_VIEW::Rects &rects = frame.node.port<VP_VIEW::Rects>("rects");
        items = {{.label = "a", .key = "a"}, {.label = "b", .key = "b"}};
        rects = {{.offset = {0, 0}, .extent = {50, 20}},
                 {.offset = {50, 0}, .extent = {50, 20}}};
        frame.input.given = {pointer({100, 200}),
                             button("left", true),
                             pointer({at, 10}),
                             button("left", false)};
        frame.node.cooked();
        frame.input.given.clear();
        for (std::size_t waited = 1; waited < late; ++waited) {
          ++frame.node.cook.frame;
          frame.node.cooked();
        }
        for (const std::string &key : comes) {
          items.push_back({.label = "new", .key = key});
          rects.push_back({.offset = {50 * static_cast<std::int32_t>(rects.size()), 0},
                           .extent = {50, 20}});
        }
        ++frame.node.cook.frame;
        rows.row(std::format("let go at {}, {} after {} -> {}",
                             at,
                             show(comes, rows.names()),
                             late,
                             frame.cooked({}, rows)));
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

  // With drags=yes, in a panel: a tab dragged along its strip sends nothing, off it that
  // tab to the docking, once, by its key, or its move's last word; the strip beside its
  // tabs the panel, as soon as it drags, and a tab nothing names so too; a close mark,
  // one at the strip's end, and a press off the strip nothing. Only where a dock seats
  // the panel, and with drags=no nowhere.
  bench.check("Hit.cpp/Hit::drag_out, a panel's strip", [](Rows &rows) {
    struct Seat {
      std::string_view drags, from;
    };
    for (const auto &[drags, from] :
         {Seat{"yes", "ide.dock.split"}, {"yes", "ide.room"}, {"yes", ""}, {"no", ""}}) {
      Framed frame({{"typed", "no"}, {"waits", "yes"}, {"drags", std::string(drags)}},
                   "ide.graph-panel.hit");
      if (!from.empty())
        frame.node.bind.in_view.connections.push_back(
            {.name = "room",
             .from = {std::string(from), "first"},
             .to = {{"ide.graph-panel.bar", "area"}}});
      frame.node.bound();
      VP_VIEW::Items &items = frame.node.port<VP_VIEW::Items>("items");
      items[1].key = "7";
      items[2] = {.label = "c", .move = "tab move \"/a b.cpp\""};
      items[3] = {.label = "d", .command = "open d"};
      items.push_back({.label = "end", .command = "end", .end = true});
      frame.node.port<VP_VIEW::Rects>("rects").push_back(
          {.offset = {160, 0}, .extent = {20, 20}});
      for (const auto &[x, what] : {std::pair<float, std::string_view>{10.0f, "a"},
                                    {40.0f, "a's close mark"},
                                    {60.0f, "b, with a key"},
                                    {110.0f, "c, a path with a blank"},
                                    {150.0f, "d, which nothing names"},
                                    {170.0f, "a button at the end"},
                                    {190.0f, "the strip beside them"},
                                    {300.0f, "off the strip"}}) {
        const std::string pressed =
            frame.cooked({pointer({x, 10}), button("left", true)}, rows);
        const std::string along =
            frame.cooked({pointer({x < 100 ? x + 20 : x - 20, 10})}, rows);
        const std::string off = frame.cooked({pointer({x, 60})}, rows);
        const std::string let_go =
            frame.cooked({pointer({x, 90}), button("left", false)}, rows);
        rows.row(std::format(
            "drags {}, its room from {}: {} pressed -> {}; along the strip -> {}; off "
            "it -> {}; on, and let go -> {}",
            drags,
            from.empty() ? "nothing" : from,
            what,
            pressed,
            along,
            off,
            let_go));
      }
    }
  });

  // A file's tab, which its content orders by its move, let go over the strip: it goes
  // before the one there, and past the last it stays last.
  bench.check("Hit.cpp/Hit::take_in, one its content orders", [](Rows &rows) {
    for (const float at : {5.0f, 60.0f, 195.0f})
      for (const std::string_view comes : {"tab move c", "other move c"}) {
        Framed frame({{"typed", "no"}});
        VP_VIEW::Items &items = frame.node.port<VP_VIEW::Items>("items");
        VP_VIEW::Rects &rects = frame.node.port<VP_VIEW::Rects>("rects");
        items = {{.label = "a", .move = "tab move a"},
                 {.label = "b", .move = "tab move b"}};
        rects = {{.offset = {0, 0}, .extent = {50, 20}},
                 {.offset = {50, 0}, .extent = {50, 20}}};
        frame.input.given = {pointer({100, 200}),
                             button("left", true),
                             pointer({at, 10}),
                             button("left", false)};
        frame.node.cooked();
        frame.input.given.clear();
        items.push_back({.label = "c", .move = std::string(comes)});
        rects.push_back({.offset = {100, 0}, .extent = {50, 20}});
        ++frame.node.cook.frame;
        const std::string first = frame.cooked({}, rows);
        ++frame.node.cook.frame;
        rows.row(std::format("let go at {}, {} comes -> {}; after -> {}",
                             at,
                             comes,
                             first,
                             frame.cooked({}, rows)));
      }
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
