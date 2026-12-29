#include "baseclasses/GpuLayout.glsl"

layout(set = 1, binding = 0) uniform Pass {
  DrawCountsIn drawn;
  DepthWrite depth;
} pass;

layout(location = 0) in float behind;

layout(location = 0) out vec4 color;

// Each pixel's place, as paint draws it, from the first instance alone, so look reads the
// image back pixel for pixel: with no instance drawn, it reads the cleared image instead.
// A later instance is black and farther, and paints over the first where the depth does
// not hold it back.
void main() {
  const uvec2 pixel = uvec2(gl_FragCoord.xy);
  const vec4 place = vec4(vec2(pixel & 255u) / 255.0, 0.0, 1.0);
  color = behind < 0.5 ? place : vec4(0.0, 0.0, 0.0, 1.0);
}
