#include "Curves.glsl"

layout(location = 0) flat out vec4 fill;
layout(location = 1) flat out vec4 room; // the area's left, top, right and bottom
// How far along its line, in pixels, for a broken curve; below zero for a whole one.
layout(location = 2) out float along;

// "But thou, Beth-lehem Ephratah, though thou be little among the thousands of Judah, yet
// out of thee shall he come forth unto me that is to be ruler in Israel; whose goings
// forth have been from of old, from everlasting." Micah 5:2

// Along the cubic its writer's handles shape, a quad a segment, half_width either side.
// A broken curve counts its pixels on from those before it, as long as the mean of its
// chord and its handles' path, which a straight piece is exactly and a quarter circle
// within a hundredth, and both run at one speed, so a dash is as long at either end.
void main() {
  const Curve curve = pass.curves.at[gl_InstanceIndex];
  const vec2 corner = quad_corner(gl_VertexIndex);
  const float t = (float(gl_VertexIndex / quad_vertices) + corner.x) / float(segments);
  const vec2 a = curve.from;
  const vec2 b = curve.from + curve.leave;
  const vec2 c = curve.to - curve.arrive;
  const vec2 d = curve.to;
  const float s = 1.0 - t;
  const vec2 point =
      s * s * s * a + 3.0 * s * s * t * b + 3.0 * s * t * t * c + t * t * t * d;
  const vec2 slope =
      3.0 * s * s * (b - a) + 6.0 * s * t * (c - b) + 3.0 * t * t * (d - c);
  // A slope of zero has no direction to normalize (GLSL02), so that point keeps an
  // upright side.
  const vec2 side =
      dot(slope, slope) > 0.0 ? normalize(vec2(-slope.y, slope.x)) : vec2(0.0, 1.0);
  gl_Position = pixel_clip(point + side * (corner.y * 2.0 - 1.0) * half_width);
  fill = role_color(pass.palette, curve.role);
  const float pixels =
      (distance(a, d) + distance(a, b) + distance(b, c) + distance(c, d)) * 0.5;
  along = curve.broken == 0u ? -1.0 : float(curve.broken - 1u) + t * pixels;
  const Rect area = pass.area.at[0];
  room = vec4(vec2(area.offset), vec2(area.offset) + vec2(area.extent));
}
