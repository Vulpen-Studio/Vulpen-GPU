#include "shared/Light.glsl"
#include "shared/Sky.glsl"

layout(location = 0) flat in vec3 normal;
layout(location = 1) in vec3 way;
layout(location = 2) flat in vec3 outward;
layout(location = 3) in float height;
layout(location = 4) flat in vec3 middle;
layout(location = 5) flat in vec4 light;

layout(location = 0) out vec4 pixel;

const float fade = 1.6; // how fast the light a wall stands in fades up it

// A cube is a mirror with no color of its own: a wall shows the light it stands on,
// brightest at its foot, and the top the sky, as either lies the way the eye's ray
// leaves it.
void main() {
  const vec3 mirrored = reflect(unit(way), unit(normal));
  const vec3 met = dot(mirrored, outward) < 0.0 ? exp(-fade * height) * light.rgb
                                                : sky(mirrored);
  pixel = shown(met + glow(way, middle, light.a) * light.rgb);
}
