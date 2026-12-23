#include "contracts/Pair.h"
#include "runtime/Operator.h"

#include <cstddef>
#include <format>
#include <span>
#include <stdexcept>

namespace {

// Writes a Pair per invocation, the struct its shader reads from the same header, and
// stops when the shader read back other sums than its members make, a frame after.
class Both final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _pairs = node.upload<VP_VIEW::Pair>("pairs");
    _sums = node.readback<float>("sums");
  }
  void cook(VP::Cook &frame) override {
    const std::span<VP_VIEW::Pair> pairs = frame.write(_pairs);
    for (std::size_t i = 0; i < pairs.size(); ++i)
      pairs[i] = {.at = {static_cast<float>(i), 2.0f}, .size = 0.5f, .sides = 3};
    const std::span<const float> sums = frame.read(_sums);
    for (std::size_t i = 0; i < sums.size(); ++i)
      if (const float sum = static_cast<float>(i) + 20.0f + 50.0f + 3000.0f;
          sums[i] != sum)
        throw std::runtime_error(
            std::format("pair {} summed to {}, not {}", i, sums[i], sum));
  }

  VP::Upload<VP_VIEW::Pair> _pairs;
  VP::Readback<float> _sums;
};

// Writes another struct of a Pair's size at the Pairs' port: the loader must refuse it.
class Mistaken final : public VP::Operator {
  void bind(VP::Bind &node) override {
    node.upload<VP_VIEW::Other>("pairs");
    node.readback<float>("sums");
  }
};

} // namespace

VP_OPERATORS(registry) {
  registry.add<Both>("Both");
  registry.add<Mistaken>("Mistaken");
}
