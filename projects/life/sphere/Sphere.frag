#include "shared/Light.glsl"

layout(location = 0) in vec3 normal;
layout(location = 1) in vec3 to_eye;
layout(location = 2) flat in vec3 to_light;
layout(location = 3) flat in vec3 tint;

layout(location = 0) out vec4 pixel;

const float specular = 0.05; // a faint sheen, so the sphere reads as round
const float shininess = 40.0;

void main() {
  pixel = vec4(phong(tint, normal, to_eye, to_light, specular, shininess), 1.0);
}
