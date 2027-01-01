#include "runtime/Operator.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <stdexcept>

namespace {

constexpr std::uint32_t room = 3; // the floats a vec3 takes
constexpr float filled = 3.0f;    // fill's amount, as the case sets it

// Writes three floats a frame, which a connection brings its own shader's tint, and stops
// when what the shader saw the frame before is not that frame's: its params as set,
// amount as fill wrote it, whatever its own param says, and tint as this C++ wrote it
// then, so a value that came a frame late ends the run.
class Driven final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _ramp = node.upload<float>("ramp", room);
    _seen = node.readback<float>("seen");
  }
  void cook(VP::Cook &frame) override {
    const std::span<const float> seen = frame.read(_seen);
    if (seen.empty() && _frames >= 2)
      throw std::runtime_error("what the shader saw never came back");
    if (!seen.empty() && _frames > 0) {
      const float last = static_cast<float>(_frames - 1);
      const std::array wanted{0.25f, filled, last, last + 1.0f, last + 2.0f, 0.75f};
      for (std::size_t i = 0; i < wanted.size(); ++i)
        if (seen[i] != wanted[i])
          throw std::runtime_error(std::format(
              "value {} was {} in frame {}, not {}", i, seen[i], _frames - 1, wanted[i]));
    }
    const std::span<float> ramp = frame.write(_ramp);
    for (std::size_t i = 0; i < ramp.size(); ++i)
      ramp[i] = static_cast<float>(_frames + i);
    ++_frames;
  }

  VP::Upload<float> _ramp;
  VP::Readback<float> _seen;
  std::uint64_t _frames = 0;
};

// Gives two floats room, one fewer than the tint a connection brings them takes.
class Short final : public VP::Operator {
  void bind(VP::Bind &node) override {
    node.upload<float>("ramp", room - 1);
  }
};

// Sets amount each frame, so no connection may end at it.
class Sets final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _amount = node.value<float>("amount");
  }
  void cook(VP::Cook &frame) override {
    frame.set(_amount, 1.0f);
  }

  VP::Value<float> _amount;
};

// Reads amount as it binds, so what a connection brought its shader would be another.
class Reads final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _amount = node.param<float>("amount");
  }

  float _amount = 0;
};

} // namespace

VP_OPERATORS(registry) {
  registry.add<Driven>("Driven");
  registry.add<Short>("Short");
  registry.add<Sets>("Sets");
  registry.add<Reads>("Reads");
}
