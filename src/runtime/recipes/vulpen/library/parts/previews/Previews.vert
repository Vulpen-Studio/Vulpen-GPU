#include "Previews.glsl"

layout(location = 0) out vec2 uv;
layout(location = 1) flat out uint image;
layout(location = 2) flat out float shown; // how much of the image shows: 1 - clear

// "As for me, I will behold thy face in righteousness: I shall be satisfied, when I
// awake, with thy likeness." Psalm 17:15

// As large as fits in the Rect at the image's own aspect, and centered, so what is behind
// the Rect shows beside it, as an image part letterboxes its picture. The index differs
// from instance to instance, so it is nonuniform (GLSL02).
void main() {
  const Preview preview = pass.previews.at[gl_InstanceIndex];
  const vec2 room = vec2(preview.extent);
  vec2 size = room;
  if (preview.image != 0u) {
    const vec2 pixels = vec2(textureSize(
        sampler2D(textures[nonuniformEXT(preview.image)], samplers[linear_clamp]), 0));
    size = pixels * min(room.x / max(pixels.x, 1.0), room.y / max(pixels.y, 1.0));
  }
  const vec2 corner = quad_corner(gl_VertexIndex);
  gl_Position = pixel_clip(vec2(preview.offset) + (room - size) * 0.5 + corner * size);
  uv = corner;
  image = preview.image;
  shown = 1.0 - preview.clear;
}
