#include "shared/Light.glsl"

layout(location = 0) flat in vec3 normal;
layout(location = 1) in vec3 to_eye;
layout(location = 2) flat in vec3 to_light;
layout(location = 3) flat in vec4 color;

layout(location = 0) out vec4 out_color;

const float specular = 0.35; // how bright a cube's highlight is
const float shininess = 24.0; // how tight it is

void main() {
  out_color = vec4(phong(color.rgb, normal, to_eye, to_light, specular, shininess), color.a);
}
