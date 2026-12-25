#include "baseclasses/GpuLayout.glsl"
#include "contracts/Camera.glsl"
#include "contracts/Light.glsl"
#include "shared/View.glsl"

layout(set = 1, binding = 0) uniform Pass {
  Cameras camera;  // a connection: the eye the sphere is seen from
  Lights light;    // a connection: lamp's
  DepthTest depth; // the sphere and its cells hide it
} pass;

layout(location = 0) out vec3 way;         // from the eye, in the camera's frame, as middle
layout(location = 1) flat out vec3 middle; // the sphere's
layout(location = 2) flat out vec4 light;

// One triangle over the whole window, as far as depth goes: its corners at (-1, -1),
// (3, -1) and (-1, 3).
void main() {
  const Camera camera = pass.camera.at[0];
  const vec2 corner = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0;
  way = vec3(vec2(corner.x, -corner.y) / lens_of(camera), 1.0);
  middle = in_view(-camera.eye.xyz, camera);
  light = pass.light.at[0].color;
  gl_Position = vec4(corner, 1.0, 1.0);
}
