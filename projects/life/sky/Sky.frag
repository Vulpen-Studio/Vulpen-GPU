#include "shared/Light.glsl"
#include "shared/Sky.glsl"

layout(location = 0) in vec3 way;
layout(location = 1) flat in vec3 middle;
layout(location = 2) flat in vec4 light;

layout(location = 0) out vec4 pixel;

void main() {
  pixel = shown(sky(unit(way)) + glow(way, middle, light.a) * light.rgb);
}
