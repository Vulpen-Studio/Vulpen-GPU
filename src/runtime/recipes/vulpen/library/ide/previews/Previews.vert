#include "Previews.glsl"

layout(location = 0) out vec2 uv;
layout(location = 1) flat out uint image;
layout(location = 2) flat out float shown; // how much of the image shows: 1 - clear

// "As for me, I will behold thy face in righteousness: I shall be satisfied, when I
// awake, with thy likeness." Psalm 17:15

// As large as fits in the Rect at the image's own aspect, and centered, so what is behind
// the Rect shows beside it, as an image part letterboxes its picture; or, as fills asks,
// filling it at that aspect, cut at its edges, the part shown moved and zoomed. A strip,
// as a ramp a pixel high, which the cut would leave under a quarter of, fills it whole,
// stretched, as a pixel or two of it would say nothing of the rest. The index differs
// from instance to instance, so it is nonuniform (GLSL02).
void main() {
  const Preview preview = pass.previews.at[gl_InstanceIndex];
  const vec2 room = vec2(preview.extent);
  vec2 pixels = max(room, vec2(1.0));
  if (preview.image != 0u)
    pixels = max(vec2(textureSize(sampler2D(textures[nonuniformEXT(preview.image)],
                                            samplers[linear_clamp]),
                                  0)),
                 vec2(1.0));
  const vec2 corner = quad_corner(gl_VertexIndex);
  if (preview.fills != 0u) {
    // Of the image, the most it holds at the Rect's aspect, centered, as fractions of it:
    // what fills the Rect; of that, the part from and to, where shown draws.
    const vec2 whole = max(room, vec2(1.0));
    const vec2 cut = whole * min(pixels.x / whole.x, pixels.y / whole.y) / pixels;
    const vec2 fill = min(cut.x, cut.y) < 0.25 ? vec2(1.0) : cut;
    const vec2 at = vec2(preview.shown) + corner * vec2(preview.shown_extent);
    const vec2 part = (at - vec2(preview.offset)) / whole;
    gl_Position = pixel_clip(at);
    uv = (1.0 - fill) * 0.5 + fill * mix(preview.from, preview.to, part);
  } else {
    const vec2 size = pixels * min(room.x / pixels.x, room.y / pixels.y);
    gl_Position = pixel_clip(vec2(preview.offset) + (room - size) * 0.5 + corner * size);
    uv = corner;
  }
  image = preview.image;
  shown = 1.0 - preview.clear;
}
