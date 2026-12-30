#include "baseclasses/GpuLayout.glsl"

layout(set = 1, binding = 0) uniform Pass {
  Texture picture; // a connection: the small picture paint drew
} pass;

layout(location = 0) out vec4 pixel;

// The window takes linear light; the picture's colors are as a screen shows them.
vec3 linear(vec3 c) {
  const vec3 curved = pow((c + 0.055) / 1.055, vec3(2.4));
  return mix(c / 12.92, curved, greaterThan(c, vec3(0.04045)));
}

// The picture by a whole number of window pixels to each of its own, the least that
// covers the window, and what is over cut evenly from its edges. Black while no wire
// brings one: an unbound picture has no size to ask for (GLSL02).
void main() {
  if (pass.picture.index == 0u) {
    pixel = vec4(0.0, 0.0, 0.0, 1.0);
    return;
  }
  const vec2 size = vec2(
      textureSize(sampler2D(textures[pass.picture.index], samplers[nearest_clamp]), 0));
  const vec2 window = vec2(frame.resolution);
  const vec2 fits = ceil(window / size);
  const float scale = max(fits.x, fits.y);
  const vec2 from_middle = floor((gl_FragCoord.xy - floor(0.5 * window)) / scale);
  const vec2 uv = (from_middle + floor(0.5 * size) + 0.5) / size;
  pixel = vec4(linear(sample_nearest(pass.picture, uv).rgb), 1.0);
}
