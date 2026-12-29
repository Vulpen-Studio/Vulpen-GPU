#include "shared/PanZoom.h"

#include "tools/bench/Bench.h"

#include <glm/geometric.hpp>

#include <cmath>
#include <format>
#include <string>
#include <tuple>
#include <utility>

// The library's shared/PanZoom.h: how far what an area shows moved, and how near it is,
// so the graph and the output panel's image move alike. Each row starts from a pan and a
// zoom a person may have reached.

namespace VP::bench {

template <> struct Shown<::PanZoom> {
  static std::string text(const ::PanZoom &view, Names &names) {
    return std::format("pan {} zoom {}", show(view.pan, names), number_text(view.zoom));
  }
};

namespace {

// Where a person may have left it: moved and zoomed in.
::PanZoom moved() {
  return {.pan = {30.0f, -12.5f}, .zoom = 1.5f};
}

bool near(glm::vec2 a, glm::vec2 b) {
  return glm::length(a - b) <= 1e-3f * (1.0f + glm::length(a) + glm::length(b));
}

} // namespace

void cases(Bench &bench) {
  bench.check("PanZoom.h/PanZoom::home", [](Rows &rows) {
    ::PanZoom view = moved();
    view.home();
    rows.row(std::format(
        "{} home -> {}", show(moved(), rows.names()), show(view, rows.names())));
  });

  bench.sweep("PanZoom.h/PanZoom::wheel", [](float turn, glm::vec2 about) {
    ::PanZoom view = moved();
    view.wheel(turn, about);
    return view;
  });
  // Past least and most as their callers go: the graph further out, to go up a level
  // there, and the image nearer, to show its pixels. Each keeps farthest below nearest,
  // as std::clamp asks.
  bench.check("PanZoom.h/PanZoom::wheel", [](Rows &rows) {
    for (const auto &[caller, farthest, nearest] :
         {std::tuple{"the graph's", 0.05f, ::PanZoom::most},
          std::tuple{"the image's", ::PanZoom::least, 10.0f * ::PanZoom::most}})
      for (const float turn : {1.0f, -1.0f, 10.0f, -10.0f, 100.0f, -100.0f}) {
        ::PanZoom view = moved();
        view.wheel(turn, {50.0f, 40.0f}, farthest, nearest);
        rows.row(std::format("{} turn {} about (50,40) -> {}",
                             caller,
                             number_text(turn),
                             show(view, rows.names())));
      }
  });
  bench.holds("PanZoom.h/PanZoom::wheel",
              "the place under the pointer stays under it, the zoom from least to most",
              [](float turn, glm::vec2 about) {
                if (!std::isfinite(turn) || !std::isfinite(about.x) ||
                    !std::isfinite(about.y) || std::abs(turn) > 100.0f ||
                    glm::length(about) > 1e6f)
                  return true;
                ::PanZoom view = moved();
                const glm::vec2 place = (about - view.pan) / view.zoom;
                view.wheel(turn, about);
                return near(view.on_screen(place), about) &&
                       view.zoom >= ::PanZoom::least && view.zoom <= ::PanZoom::most;
              });

  bench.sweep("PanZoom.h/PanZoom::on_screen",
              [](glm::vec2 at) { return moved().on_screen(at); });

  // A divider dragged step by step, and back to where it was: the middle of what shows
  // stays the area's middle at each, an odd size's half pixel left out.
  bench.check("PanZoom.h/PanZoom::recenter", [](Rows &rows) {
    ::PanZoom view = moved();
    glm::uvec2 room{640, 361};
    for (const glm::uvec2 to : {glm::uvec2{641, 361}, {900, 360}, {31, 7}, {640, 361}}) {
      view.recenter(room, to);
      rows.row(std::format("({},{}) to ({},{}) -> {}",
                           room.x,
                           room.y,
                           to.x,
                           to.y,
                           show(view, rows.names())));
      room = to;
    }
  });
  bench.check("PanZoom.h/PanZoom::refit", [](Rows &rows) {
    for (const glm::vec2 size : {glm::vec2{1280, 720}, {512, 512}, {0, 0}}) {
      ::PanZoom view = moved();
      glm::vec2 room{640, 360};
      for (const glm::vec2 to : {glm::vec2{320, 360}, {900, 200}, {640, 360}}) {
        view.refit(room, to, size);
        rows.row(std::format("a picture of {}, {} to {} -> {}",
                             show(size, rows.names()),
                             show(room, rows.names()),
                             show(to, rows.names()),
                             show(view, rows.names())));
        room = to;
      }
    }
  });
  bench.holds("PanZoom.h/PanZoom::refit",
              "what of the picture was in the area's middle stays there",
              [](glm::vec2 from, glm::vec2 to) {
                const auto sized = [](glm::vec2 room) {
                  return room.x >= 1.0f && room.y >= 1.0f && room.x <= 1e4f &&
                         room.y <= 1e4f;
                };
                if (!sized(from) || !sized(to))
                  return true;
                const glm::vec2 size{1280, 720};
                const auto middle = [&](const ::PanZoom &view, glm::vec2 room) {
                  const auto [top_left, reach] = view.shows(room, size);
                  return (room / 2.0f - top_left) / reach;
                };
                ::PanZoom view = moved();
                const glm::vec2 before = middle(view, from);
                view.refit(from, to, size);
                return near(middle(view, to), before);
              });
  bench.sweep("PanZoom.h/PanZoom::fitted", [](glm::vec2 room, glm::vec2 size) {
    return ::PanZoom::fitted(room, size);
  });

  bench.sweep("PanZoom.h/PanZoom::shows",
              [](glm::vec2 room, glm::vec2 size) { return moved().shows(room, size); });
  bench.holds("PanZoom.h/PanZoom::shows",
              "unmoved, a picture fits its room at its aspect, centered",
              [](glm::vec2 room, glm::vec2 size) {
                if (!(room.x > 0.0f && room.y > 0.0f && size.x > 0.0f && size.y > 0.0f) ||
                    room.x > 1e6f || room.y > 1e6f || size.x > 1e6f || size.y > 1e6f ||
                    size.x < 1e-3f || size.y < 1e-3f)
                  return true;
                const auto [top_left, reach] = ::PanZoom{}.shows(room, size);
                const bool fits = reach.x <= room.x * 1.0001f &&
                                  reach.y <= room.y * 1.0001f &&
                                  (near({reach.x, 0.0f}, {room.x, 0.0f}) ||
                                   near({0.0f, reach.y}, {0.0f, room.y}));
                return fits && near(top_left + reach / 2.0f, room / 2.0f) &&
                       std::abs(reach.x * size.y - reach.y * size.x) <=
                           1e-3f * reach.x * size.y;
              });
}

} // namespace VP::bench
