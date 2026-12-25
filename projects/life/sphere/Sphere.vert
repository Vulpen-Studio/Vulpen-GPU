#include "baseclasses/GpuLayout.glsl"
#include "contracts/Camera.glsl"
#include "contracts/Light.glsl"
#include "shared/Cube.glsl"
#include "shared/View.glsl"

layout(set = 1, binding = 0) uniform Pass {
  Cameras camera;   // a connection: the eye the sphere is seen from, which a drag turns
  Lights light;     // a connection: lamp's, which the sphere gives
  vec3 color;       // a param: its own, dimmer than its edge, so its cells stand out on it
  DepthWrite depth; // the sphere hides the cells on its far side
} pass;

layout(location = 0) out vec3 way;         // from the eye, in the camera's frame, as middle
layout(location = 1) flat out vec3 middle; // the sphere's
layout(location = 2) flat out vec4 light;
layout(location = 3) flat out vec3 color;

// The squares along a side of each of the cube's six faces the sphere is drawn of, two
// triangles each: vertex_count = 6 faces * 32 * 32 squares * 6 vertices = 36864. Each
// lies a little inside the sphere the cells stand on, so no cell sinks into it.
const int side = 32;

// The unit sphere, bent from the cube's faces as the cells are, so its squares come out
// about the same size all round.
void main() {
  const Camera camera = pass.camera.at[0];
  const int square = gl_VertexIndex / quad_vertices;
  const int face = square / (side * side);
  const ivec2 cell = ivec2(square % side, square / side % side);
  const vec2 at = (vec2(cell) + quad_corner(gl_VertexIndex)) * (2.0 / float(side)) - 1.0;
  const vec3 point = on_sphere(at, face);

  way = in_view(point - camera.eye.xyz, camera);
  middle = in_view(-camera.eye.xyz, camera);
  light = pass.light.at[0].color;
  color = pass.color;
  gl_Position = seen(point, camera);
}
