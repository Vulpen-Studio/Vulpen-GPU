#include "Previews.glsl"

layout(location = 0) in vec2 uv;
layout(location = 1) flat in uint image;
layout(location = 2) flat in float shown;
layout(location = 0) out vec4 color;

// "And they shall see his face; and his name shall be in their foreheads."
// Revelation 22:4

// Premultiplied, as the rects part draws, so less of the image is as much more of what
// lies under it.
void main() {
  color = sample_linear(Texture(image), uv) * shown;
}
