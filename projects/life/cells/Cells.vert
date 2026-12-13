#include "baseclasses/GpuLayout.glsl"
#include "contracts/Camera.glsl"
#include "contracts/Cell.glsl"
#include "shared/Cube.glsl"

layout(set = 1, binding = 0) uniform Pass {
  Cells cells;    // a connection: the engine's, an instance each, as instance_count counts
  Cameras camera; // a connection: the eye the sphere is seen from, which a drag turns
} pass;

layout(location = 0) out vec4 frag_color;

const float gap = 0.1; // of a cell's side, left open toward the next
const float pi = 3.14159265358979;
// What a cell at the sphere's rim keeps of its color, so the sphere reads as round.
const float rim_light = 0.3;

// A point of a cube's face, -1 to 1 across it, on the unit sphere. Each step across the
// face turns the same angle as seen from the middle, an eighth of a turn from its middle
// to an edge, so a cell near an edge comes out about as large as one in the middle,
// where straight lines from the cube would shrink it to a third of the area.
vec3 on_sphere(vec2 at, int face) {
  const vec2 even = tan(0.25 * pi * at);
  return normalize(vec3(face_normal[face]) + even.x * vec3(face_x[face]) +
                   even.y * vec3(face_y[face]));
}

// A point as the camera sees it, square in the middle of any window, its depth counted
// from the camera's near, as the mesh part projects its corners.
vec4 seen(vec3 at, Camera camera) {
  const vec3 from = at - camera.eye.xyz;
  const vec3 view = vec3(
      dot(from, camera.right.xyz), dot(from, camera.up.xyz), dot(from, camera.ahead.xyz));
  const vec2 size = vec2(frame.resolution);
  const vec2 lens = camera.ahead.w * min(size.yx / size, vec2(1.0));
  return vec4(view.x * lens.x, -view.y * lens.y, view.z - camera.right.w, view.z);
}

// Each cell alive a square of two triangles bent onto the sphere; a dead one, or one on
// the far side, goes outside clip space, so it draws nothing. The far side is judged by
// the cell's middle, so all six vertices of a cell go together.
void main() {
  uint cell_index = gl_InstanceIndex;
  Cell c = pass.cells.at[cell_index];
  const Camera camera = pass.camera.at[0];
  const int face = int(c.position.z);
  vec3 middle = on_sphere(c.position.xy + 0.5 * c.position.w, face);
  float facing = dot(middle, normalize(camera.eye.xyz - middle));

  if (c.states.x != alive || facing <= 0.0) {
    frag_color = vec4(0.0);
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    return;
  }

  vec2 corner = (0.5 * gap + (1.0 - gap) * quad_corner(gl_VertexIndex)) * c.position.w;
  gl_Position = seen(on_sphere(c.position.xy + corner, face), camera);
  frag_color = vec4(c.color.rgb * mix(rim_light, 1.0, facing), c.color.a);
}
