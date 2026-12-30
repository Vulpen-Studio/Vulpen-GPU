#include "Curves.glsl"

layout(location = 0) flat in vec4 fill;
layout(location = 1) flat in vec4 room;
layout(location = 2) in float along;
layout(location = 0) out vec4 color;

// "And the light shineth in darkness; and the darkness comprehended it not." John 1:5

// Nothing past the area's edge, where a pixel's center counts as a Rect counts a point,
// nor in the gaps between a broken curve's dashes; every draw blends premultiplied, so
// nothing there leaves what is drawn as it was, and no fragment is discarded.
void main() {
  const vec2 at = gl_FragCoord.xy;
  const bool inside = all(greaterThanEqual(at, room.xy)) && all(lessThan(at, room.zw));
  const bool dash = along < 0.0 || mod(along, dash_step) < dash_length;
  color = inside && dash ? fill : vec4(0.0);
}
