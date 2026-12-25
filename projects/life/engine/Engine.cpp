#include "runtime/Operator.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <utility>

namespace {

// How far the pointer may move between a press and its end and still click, a share of
// the window's shorter side, so it is as far in a pane that shows the window smaller:
// farther, it is a drag, which turns the sphere.
constexpr float click_reach = 0.01f;
// How much of the pointer's last way says where it was going, a share as click_reach is:
// enough that a hand's tremble as it presses does not turn it.
constexpr float trail_length = 0.04f;

// When the cells step: a generation every frames_per_generation frames, counted from the
// frame index, once they started from seed-cells' cells, at the first frame and at the
// node's command; with generations set, so many after each seed, then held, so a picture
// shows the same cells whenever it is taken (C01). A click sets a glider where it lands,
// flying the way the pointer was going, but for a double click's second, which brings the
// camera home. Engine.comp keeps the cells in two buffers, each generation written into
// the one the last was not, so the count of generations written, a glider's frame too,
// says which holds them.
class Engine final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _generation = node.value<std::uint32_t>("generation");
    _stepping = node.value<std::uint32_t>("stepping");
    _seeding = node.value<std::uint32_t>("seeding");
    _placing = node.value<std::uint32_t>("placing");
    _clicked = node.value<glm::vec2>("clicked");
    _heading = node.value<glm::vec2>("heading");
    _frames_per_generation = node.param<std::uint32_t>("frames_per_generation");
    _generations =
        node.sets("generations") ? node.param<std::uint32_t>("generations") : 0;
    // Every view's commands share one port, so the command carries the node's own name.
    const std::string name = node.name();
    _seed = node.command(std::format("{} seed", name.substr(name.rfind('.') + 1)),
                         "starts the cells again from seed-cells' cells");
  }

  void cook(VP::Cook &frame) override {
    const bool seeding = std::exchange(_seed_asked, false);
    if (seeding)
      _stepped = 0;
    const bool stepping = !seeding && _frames_per_generation != 0 &&
                          frame.index() % _frames_per_generation == 0 &&
                          (_generations == 0 || _stepped < _generations);
    if (stepping)
      ++_stepped;
    const glm::vec2 size(frame.resolution());
    const float across = std::min(size.x, size.y);
    std::optional<glm::vec2> click;
    for (const VP::Event &event : frame.input().events())
      if (clicks(event, across))
        click = _pointer;
    follow(frame.input().pointer(), across);
    frame.set(_generation, _written);
    frame.set(_seeding, std::uint32_t{seeding});
    frame.set(_stepping, std::uint32_t{stepping});
    frame.set(_placing, std::uint32_t{click.has_value()});
    frame.set(_clicked, click.value_or(glm::vec2(0.0f)));
    frame.set(_heading, _pressed_heading);
    if (seeding || stepping || click)
      ++_written;
  }

  void command(VP::Call &call) override {
    if (!call.is(_seed))
      return;
    _seed_asked = true;
    call.reply("the cells start again from seed-cells' cells");
  }

  // The trail's end comes after the pointer, trail_length behind it at most, as if on a
  // string, so the way from it to the pointer is the way the pointer goes.
  void follow(glm::vec2 at, float across) {
    _pointer = at;
    const glm::vec2 trail = _pointer - _trail_end;
    const float longest = trail_length * across;
    if (glm::length(trail) > longest)
      _trail_end = _pointer - longest * glm::normalize(trail);
  }

  // Follows the pointer, and says whether the event ends a click.
  bool clicks(const VP::Event &event, float across) {
    if (event.kind == VP::Event::Kind::pointer) {
      follow(event.at, across);
      _clicking = _clicking && glm::distance(_pointer, _pressed) <= click_reach * across;
    } else if (event.kind == VP::Event::Kind::button && event.name == "left") {
      if (!event.down)
        return std::exchange(_clicking, false);
      _pressed = _pointer;
      _pressed_heading = _pointer - _trail_end;
      _clicking = event.presses == 1;
    }
    return false;
  }

  VP::Value<std::uint32_t> _generation;
  VP::Value<std::uint32_t> _stepping;
  VP::Value<std::uint32_t> _seeding;
  VP::Value<std::uint32_t> _placing;
  VP::Value<glm::vec2> _clicked;
  VP::Value<glm::vec2> _heading;
  std::uint32_t _frames_per_generation = 0;
  std::uint32_t _generations = 0; // after each seed, 0 for no end
  VP::Command _seed;
  std::uint32_t _written = 0; // the cells, the seed's and a glider's too; wraps, keeping
                              // parity
  std::uint32_t _stepped = 0; // generations stepped since the last seed
  bool _seed_asked = true;    // the first frame starts the cells from the seed
  glm::vec2 _pointer{};
  glm::vec2 _trail_end{};
  glm::vec2 _pressed{};         // where the left button went down
  glm::vec2 _pressed_heading{}; // the way the pointer was going then
  bool _clicking = false;       // it is down, and the pointer still near there
};

} // namespace

VP_OPERATOR(Engine);
