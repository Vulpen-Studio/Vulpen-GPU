#pragma once

#include "contracts/Rect.h"

#include <optional>
#include <string>

namespace VP_VIEW {

// "And looking upon Jesus as he walked, he saith, Behold the Lamb of God!" John 1:36

// What the pointer does over the panels a docking part seats, as the node following it
// hands it to the one drawing over them, which reads no input of its own (RV11): where
// it is, in pixels; whether it holds the seam above the area, which follows it then;
// where a panel dragged would go, let go now; and, at rest over a panel's mark, the line
// a press there sends, with that mark, none while the line is empty.
struct Pointed {
  glm::vec2 at{};
  bool parting = false;
  std::optional<Rect> drop;
  std::string tip;
  Rect tipped{};
};

} // namespace VP_VIEW
