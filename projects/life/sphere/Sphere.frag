#include "shared/Light.glsl"

layout(location = 0) in vec3 way;
layout(location = 1) flat in vec3 middle;
layout(location = 2) flat in vec4 light;
layout(location = 3) flat in vec3 color;

layout(location = 0) out vec4 pixel;

void main() {
  pixel = shown(mix(color, light.rgb, sqrt(glow(way, middle, light.a))));
}
