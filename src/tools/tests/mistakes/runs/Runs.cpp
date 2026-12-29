#include "runtime/Operator.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <stdexcept>

namespace {

constexpr std::uint32_t all = 64;  // the node's invocations
constexpr std::uint32_t half = 32; // one workgroup of them

// Stops when the counts read back are not the runs of the frames before: each element
// below half counts lower runs a frame and each from it on upper, and by the third
// frame the GPU has written them.
void check(std::span<const float> counts,
           std::uint64_t frames,
           float lower,
           float upper) {
  if (counts.empty() && frames >= 2)
    throw std::runtime_error("the counts never came back");
  for (std::size_t i = 0; i < counts.size(); ++i)
    if (const float runs = (i < half ? lower : upper) * static_cast<float>(frames);
        counts[i] != runs)
      throw std::runtime_error(std::format(
          "element {} ran {} times in {} frames, not {}", i, counts[i], frames, runs));
}

// Runs its compute three times a frame, the second over the first half alone, and stops
// when the GPU counted other runs.
class Runs final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _counts = node.readback<float>("counts");
  }
  void cook(VP::Cook &frame) override {
    check(frame.read(_counts), _frames++, 3.0f, 2.0f);
    frame.dispatch(all);
    frame.dispatch(half);
    frame.dispatch(all);
  }

  VP::Readback<float> _counts;
  std::uint64_t _frames = 0;
};

// Asks each frame for no run, and stops when the GPU ran its compute anyway.
class Rests final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _counts = node.readback<float>("counts");
  }
  void cook(VP::Cook &frame) override {
    check(frame.read(_counts), _frames++, 0.0f, 0.0f);
    frame.dispatch(0);
  }

  VP::Readback<float> _counts;
  std::uint64_t _frames = 0;
};

// Asks for more invocations than its node counts, so its operator must stop.
class Greedy final : public VP::Operator {
  void cook(VP::Cook &frame) override {
    frame.dispatch(2 * all);
  }
};

// Asks for a part of a workgroup, so its operator must stop.
class Partial final : public VP::Operator {
  void cook(VP::Cook &frame) override {
    frame.dispatch(half + 8);
  }
};

// Asks for one run more than a frame takes, so its operator must stop.
class Endless final : public VP::Operator {
  void cook(VP::Cook &frame) override {
    for (std::size_t run = 0; run <= VP::most_dispatches; ++run)
      frame.dispatch(half);
  }
};

// Sets a value its bind never asked for, so its operator must stop: the write would land
// on the block's first field, here the address of the buffer the runs are counted in.
class Unmade final : public VP::Operator {
  void cook(VP::Cook &frame) override {
    frame.set(_phase, 1.0f);
  }

  VP::Value<float> _phase;
};

} // namespace

VP_OPERATORS(registry) {
  registry.add<Runs>("Runs");
  registry.add<Rests>("Rests");
  registry.add<Greedy>("Greedy");
  registry.add<Partial>("Partial");
  registry.add<Endless>("Endless");
  registry.add<Unmade>("Unmade");
}
