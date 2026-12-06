#pragma once

#include "runtime/Operator.h"

#include <array>
#include <cstdint>

namespace VP_VIEW {

// "For the invisible things of him from the creation of the world are clearly seen, being
// understood by the things that are made, even his eternal power and Godhead; so that
// they are without excuse:" Romans 1:20

// contracts/Preview.glsl's Preview, member for member, as C++ writes it; the loader holds
// it to the shader's (RA03). std430 aligns it as its ivec2, so a list of them steps 24
// bytes.
struct alignas(8) Preview {
  glm::ivec2 offset{};
  glm::uvec2 extent{};
  std::uint32_t image = 0;
  float clear = 0.0f;

  static constexpr auto members() {
    return std::array{VP_MEMBER(Preview, offset),
                      VP_MEMBER(Preview, extent),
                      VP_MEMBER(Preview, image),
                      VP_MEMBER(Preview, clear)};
  }
};

} // namespace VP_VIEW
