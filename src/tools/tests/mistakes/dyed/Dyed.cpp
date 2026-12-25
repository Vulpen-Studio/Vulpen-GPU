#include "runtime/Operator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <stdexcept>
#include <string_view>

namespace {

struct Held {
  std::string_view format; // as GLSL names it, in Dyed.comp's order
  int channels = 0;
  bool light = false; // whether it holds what is past white
};

constexpr std::array<Held, 13> held{{{"r8", 1, false},
                                     {"rg8", 2, false},
                                     {"rgba8", 4, false},
                                     {"rgb10_a2", 4, false},
                                     {"r16", 1, false},
                                     {"rgba16", 4, false},
                                     {"r16f", 1, true},
                                     {"rg16f", 2, true},
                                     {"rgba16f", 4, true},
                                     {"r11f_g11f_b10f", 3, true},
                                     {"r32f", 1, true},
                                     {"rg32f", 2, true},
                                     {"rgba32f", 4, true}}};
constexpr glm::vec4 color{4.0f, 0.2f, 0.4f, 1.0f};    // as Dyes.comp stores it
constexpr glm::vec4 left_out{0.0f, 0.0f, 0.0f, 1.0f}; // a channel a format has not
constexpr float unfed = -1.0f; // Dyed.comp's, of an image no connection brings: skipped
constexpr float tolerance = 0.5f / 255.0f;
constexpr std::uint64_t first_read = 2; // a readback lags a frame behind its pass

// Stops when a format reads back as another color than dyes stored into it, as when the
// loader made the image of another format than the shader stores (GLSL02).
class Dyed final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _colors = node.readback<glm::vec4>("colors");
  }

  void cook(VP::Cook &frame) override {
    const std::span<const glm::vec4> colors = frame.read(_colors);
    if (colors.empty() && frame.index() >= first_read)
      throw std::runtime_error("nothing read back: dyed's dispatch never ran");
    for (std::size_t at = 0; !colors.empty() && at < held.size(); ++at)
      for (int channel = 0; colors[at].a != unfed && channel < 4; ++channel) {
        const float whole =
            channel < held[at].channels ? color[channel] : left_out[channel];
        const float stored = held[at].light ? whole : std::min(whole, 1.0f);
        if (std::abs(colors[at][channel] - stored) > tolerance)
          throw std::runtime_error(std::format("{}: channel {} read back as {}, but dyes "
                                               "stored {}",
                                               held[at].format,
                                               channel,
                                               colors[at][channel],
                                               stored));
      }
  }

  VP::Readback<glm::vec4> _colors;
};

} // namespace

VP_OPERATOR(Dyed);
