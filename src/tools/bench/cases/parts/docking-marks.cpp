#include "docking-marks/DockingMarks.cpp"

#include "tools/bench/Bench.h"
#include "tools/bench/Contracts.h"
#include "tools/bench/Fakes.h"

#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The library's parts/docking-marks: what it draws over the panels a docking part seats,
// from the seats alone. Its line round the panel in focus lies on the seam a side shares,
// so both panels beside a seam light the same pixels there; the line over a desk lies on
// the seam above it, as high as a menubar button's, and covers nothing of the desk.

namespace VP::bench {

namespace {

// A desk of 1000 by 600: a panel at the left as high as the desk, and two at the right,
// one over the other, a seam of 4 pixels between each.
VP_VIEW::Seats three_panels() {
  const auto seated = [](std::string_view name, const VP_VIEW::Rect &area) {
    return VP_VIEW::Seated{
        .panel = std::string(name),
        .area = area,
        .strip = {.offset = area.offset, .extent = {area.extent.x, 24}}};
  };
  return {.area = {.offset = {0, 0}, .extent = {1000, 600}},
          .cell = {8, 16},
          .seated = {seated("left", {.offset = {0, 0}, .extent = {498, 600}}),
                     seated("over", {.offset = {502, 0}, .extent = {498, 298}}),
                     seated("under", {.offset = {502, 302}, .extent = {498, 298}})},
          .seams = {{.offset = {498, 0}, .extent = {4, 600}},
                    {.offset = {502, 298}, .extent = {498, 4}}}};
}

// The Rects a cook of the seats draws, the pointer where given.
std::vector<VP_VIEW::Rect> drawn(const VP_VIEW::Seats &seats, glm::vec2 pointer) {
  Running<DockingMarks> node({});
  node.bound();
  node.port<VP_VIEW::Seats>("seats") = seats;
  node.port<VP_VIEW::Pointed>("pointed").at = pointer;
  node.port<VP_VIEW::Metrics>("font").font.cell = seats.cell;
  node.cooked();
  const std::span<const std::byte> bytes =
      std::span(node.cook.written[0]).first(node.cook.used[0] * sizeof(VP_VIEW::Rect));
  const auto *first = reinterpret_cast<const VP_VIEW::Rect *>(bytes.data());
  return {first, first + node.cook.used[0]};
}

} // namespace

void cases(Bench &bench) {
  // The panels alone, then with each in focus: the frames round all three stay, and the
  // four Rects of the line come after; on a shared side both panels give the same pixels.
  // Then the pointer on the upright seam, which is lit whole over the line.
  bench.check("DockingMarks.cpp/DockingMarks::cook", [](Rows &rows) {
    VP_VIEW::Seats seats = three_panels();
    const auto row = [&](std::string_view what, glm::vec2 pointer) {
      rows.row(std::format("{} -> {}", what, show(drawn(seats, pointer), rows.names())));
    };
    const glm::vec2 away{100.0f, 300.0f};
    row("none in focus", away);
    for (std::size_t at = 0; at < seats.seated.size(); ++at) {
      seats.framed = at;
      row(std::format("{} in focus", seats.seated[at].panel), away);
    }
    row("under in focus, the pointer on the upright seam", {500.0f, 300.0f});
  });

  // Two desks beside each other under the menubar's divider, whose panels have no strip:
  // the one with the keys has its line on that divider, as wide as the desk; under the
  // pointer the divider is lit whole. A desk alone has none.
  bench.check("DockingMarks.cpp/DockingMarks::cook", [](Rows &rows) {
    const auto desk = [](std::string_view name, const VP_VIEW::Rect &area) {
      return VP_VIEW::Seated{.panel = std::string(name), .area = area};
    };
    VP_VIEW::Seats seats{
        .area = {.offset = {0, 28}, .extent = {1000, 572}},
        .cell = {8, 16},
        .seated = {desk("ide", {.offset = {0, 28}, .extent = {498, 572}}),
                   desk("wave", {.offset = {502, 28}, .extent = {498, 572}})},
        .seams = {{.offset = {498, 28}, .extent = {4, 572}}}};
    seats.parting.seam = {.offset = {0, 24}, .extent = {1000, 4}};
    const auto row = [&](std::string_view what, glm::vec2 pointer) {
      rows.row(std::format("{} -> {}", what, show(drawn(seats, pointer), rows.names())));
    };
    const glm::vec2 away{100.0f, 300.0f};
    for (std::size_t at = 0; at < seats.seated.size(); ++at) {
      seats.framed = at;
      row(std::format("{}'s desk current", seats.seated[at].panel), away);
    }
    row("wave's desk current, the pointer on the divider", {100.0f, 26.0f});
    seats.seated.pop_back();
    seats.framed = 0;
    row("one desk alone", away);
  });

  // Where the line over a desk goes: the menubar's divider, the seam under another desk
  // over it, and with neither, as with a bar that has no divider, the desk's first
  // pixels; a seam beside it, or one ending elsewhere, is none of its own.
  bench.check("DockingMarks.cpp/line_over", [](Rows &rows) {
    const VP_VIEW::Rect divider{.offset = {0, 24}, .extent = {1000, 4}};
    const VP_VIEW::Rect upper{.offset = {0, 28}, .extent = {1000, 284}};
    const VP_VIEW::Rect lower{.offset = {0, 316}, .extent = {1000, 284}};
    const std::vector<VP_VIEW::Rect> between{{.offset = {0, 312}, .extent = {1000, 4}}};
    const auto row = [&](std::string_view what,
                         const VP_VIEW::Rect &area,
                         const VP_VIEW::Rect &parting,
                         const std::vector<VP_VIEW::Rect> &seams) {
      rows.row(std::format(
          "{} -> {}", what, show(line_over(area, parting, seams), rows.names())));
    };
    row("the upper of two", upper, divider, between);
    row("the lower of two", lower, divider, between);
    row("a bar with no divider", upper, {}, between);
    row("a seam beside it", lower, {}, {{.offset = {1000, 28}, .extent = {4, 288}}});
    row("a seam of half its width",
        lower,
        {},
        {{.offset = {0, 312}, .extent = {500, 4}}});
  });

  // One panel as large as the desk, the others hidden with their seams: a line inside it
  // on every side; and a seam too thin for the line, which leaves it inside the panel.
  bench.check("DockingMarks.cpp/focus_around", [](Rows &rows) {
    const VP_VIEW::Rect all{.offset = {0, 0}, .extent = {1000, 600}};
    const VP_VIEW::Rect left{.offset = {0, 0}, .extent = {498, 600}};
    const auto row = [&](std::string_view what,
                         const VP_VIEW::Rect &area,
                         const std::vector<VP_VIEW::Rect> &seams) {
      rows.row(
          std::format("{} -> {}", what, show(focus_around(area, seams), rows.names())));
    };
    row("alone", all, {});
    row("beside a seam of no width", all, {{.offset = {1000, 0}, .extent = {0, 600}}});
    row("beside a seam of 1", left, {{.offset = {498, 0}, .extent = {1, 600}}});
    row("beside a seam of 3", left, {{.offset = {498, 0}, .extent = {3, 600}}});
    row("beside a seam past its end", left, {{.offset = {498, 600}, .extent = {4, 100}}});
  });

  // The pixels one panel lights on the seam it shares are those the other lights there.
  bench.check("DockingMarks.cpp/focus_around", [](Rows &rows) {
    const VP_VIEW::Seats seats = three_panels();
    const auto edges = [&](std::size_t at) {
      const VP_VIEW::Rect round = focus_around(seats.seated[at].area, seats.seams);
      return std::pair(round.offset, round.offset + glm::ivec2(round.extent));
    };
    rows.row(std::format("left's right line ends at {}, over's left line starts at {}, "
                         "under's at {}; over's lower ends at {}, under's upper starts "
                         "at {}",
                         edges(0).second.x,
                         edges(1).first.x,
                         edges(2).first.x,
                         edges(1).second.y,
                         edges(2).first.y));
  });
}

} // namespace VP::bench
