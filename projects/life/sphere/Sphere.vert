#include "baseclasses/GpuLayout.glsl"
#include "contracts/Camera.glsl"
#include "shared/Cube.glsl"
#include "shared/Light.glsl"

layout(set = 1, binding = 0) uniform Pass {
  Cameras camera;   // a connection: the eye the sphere is seen from, which a drag turns
  vec4 tint;        // a param: the sphere's color, dark, so its cells stand out on it
  DepthWrite depth; // the sphere hides the cells on its far side
} pass;

layout(location = 0) out vec3 normal;
layout(location = 1) out vec3 to_eye;
layout(location = 2) flat out vec3 to_light;
layout(location = 3) flat out vec3 tint;

// The squares along a side of each of the cube's six faces the sphere is drawn of, two
// triangles each: vertex_count = 6 faces * 32 * 32 squares * 6 vertices = 36864. Each
// lies a little inside the sphere the cells stand on, so no cell sinks into it.
const int side = 32;

// A point as the camera sees it, square in the middle of any window, its depth counted
// from the camera's near, as cells projects its cubes.
vec4 seen(vec3 at, Camera camera) {
  const vec3 from = at - camera.eye.xyz;
  const vec3 view = vec3(
      dot(from, camera.right.xyz), dot(from, camera.up.xyz), dot(from, camera.ahead.xyz));
  const vec2 size = vec2(frame.resolution);
  const vec2 lens = camera.ahead.w * min(size.yx / size, vec2(1.0));
  return vec4(view.x * lens.x, -view.y * lens.y, view.z - camera.right.w, view.z);
}

// The unit sphere, bent from the cube's faces as the cells are, so its squares come out
// about the same size all round; its normal is where it lies, so the light rounds it
// smoothly across the squares.
void main() {
  const Camera camera = pass.camera.at[0];
  const int square = gl_VertexIndex / quad_vertices;
  const int face = square / (side * side);
  const ivec2 cell = ivec2(square % side, square / side % side);
  const vec2 at = (vec2(cell) + quad_corner(gl_VertexIndex)) * (2.0 / float(side)) - 1.0;
  const vec3 point = on_sphere(at, face);

  normal = point;
  to_eye = camera.eye.xyz - point;
  to_light = toward_light(camera.right.xyz, camera.up.xyz, camera.ahead.xyz);
  tint = pass.tint.rgb;
  gl_Position = seen(point, camera);
}
