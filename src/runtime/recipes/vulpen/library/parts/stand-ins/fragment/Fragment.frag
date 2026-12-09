// The stage a lone .vert lacks, as a box draws it alone: grey, each facet lit by how it
// slopes away, so its shape shows. The slope is how fast a pixel's depth changes across
// the image, as 1/w does under a perspective, and the depth itself without one; a facet
// facing the viewer shows light grey. It reads no varying, so it draws with any .vert.
#include "baseclasses/GpuLayout.glsl" // frame.resolution, a scale for the slope

layout(location = 0) out vec4 pixel;

// From the top left, toward the viewer.
const vec3 light = normalize(vec3(-0.5, -0.5, 1.0));

// "To give light to them that sit in darkness and in the shadow of death, to guide our
// feet into the way of peace." Luke 1:79

void main() {
  const float depth = log(gl_FragCoord.w) + gl_FragCoord.z;
  const vec2 slope = vec2(dFdx(depth), dFdy(depth)) * vec2(frame.resolution);
  const vec3 facing = normalize(vec3(-slope, 1.0));
  pixel = vec4(vec3(0.3 + 0.7 * max(dot(facing, light), 0.0)), 1.0);
}
