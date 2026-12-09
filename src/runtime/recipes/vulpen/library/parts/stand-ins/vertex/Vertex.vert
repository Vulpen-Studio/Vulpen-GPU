// The stage a lone .frag lacks, as a box draws it alone: one triangle over the whole
// image, so each of its pixels runs the .frag once, with the start's varyings across it:
// uv from 0 at the image's top left to 1 at its bottom right, and a color a corner of the
// triangle, red, green and blue, as the start's .vert blends them.
#include "baseclasses/GpuLayout.glsl"

// At the locations and types the start's .frag reads them.
layout(location = 0) out vec3 color;
layout(location = 1) out vec2 uv;

// "For the earth shall be filled with the knowledge of the glory of the LORD, as the
// waters cover the sea." Habakkuk 2:14

void main() {
  // (0, 0), (2, 0) and (0, 2): the image is the square from 0 to 1 inside them.
  const vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0;
  uv = corner;
  color = vec3(1.0 - 0.5 * (corner.x + corner.y), 0.5 * corner.x, 0.5 * corner.y);
  gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
