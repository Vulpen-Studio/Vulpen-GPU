#include "baseclasses/GpuLayout.glsl"

layout(set = 1, binding = 0) uniform Pass {
  DrawCountsIn drawn; // its instance count, which count's invocations add up to
  DepthWrite depth;   // the nearest instance's depth, which seen samples
} pass;

layout(location = 0) out float behind; // how many instances lie in front of this one

// Each instance one triangle over the whole image, each later one farther, so the first
// stays in front only where the depth is written and tested, and the depth holds its.
void main() {
  const vec2 corner = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
  const float far = float(gl_InstanceIndex + 1) / 8.0;
  gl_Position = vec4(corner * 2.0 - 1.0, far, 1.0);
  behind = float(gl_InstanceIndex);
}
