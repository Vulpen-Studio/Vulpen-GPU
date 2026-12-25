#include "baseclasses/GpuLayout.glsl"
#include "contracts/Camera.glsl"
#include "contracts/Cell.glsl"
#include "contracts/Light.glsl"
#include "shared/Cube.glsl"
#include "shared/View.glsl"

layout(set = 1, binding = 0) uniform Pass {
  Cells cells;      // a connection: the engine's, an instance each, as instance_count counts
  Cameras camera;   // a connection: the eye the sphere is seen from, which a drag turns
  Lights light;     // a connection: lamp's, which the sphere gives
  DepthWrite depth; // a cube hides what lies behind it, the sphere and the other cubes
} pass;

// Each in the camera's frame, x right, y up the picture, z ahead.
layout(location = 0) flat out vec3 normal;  // one a side, so each side shows flat
layout(location = 1) out vec3 way;          // from the eye
layout(location = 2) flat out vec3 outward; // the sphere's normal where the cube stands
layout(location = 3) out float height;      // 0 at the cube's foot, 1 at its top
layout(location = 4) flat out vec3 middle;  // the sphere's
layout(location = 5) flat out vec4 light;

const float gap = 0.1; // of a cell's side, left open toward the next

// A corner of one of a cube's five sides that can show, 0 to 1 across the cell (x, y)
// and up it (z): side 0 is the top, 1 to 4 its walls; its bottom lies on the sphere,
// which hides it.
vec3 side_corner(int side, vec2 quad) {
  return side == 0   ? vec3(quad, 1.0)
       : side == 1 ? vec3(quad.x, 0.0, quad.y)
       : side == 2 ? vec3(quad.x, 1.0, quad.y)
       : side == 3 ? vec3(0.0, quad.x, quad.y)
                   : vec3(1.0, quad.x, quad.y);
}

// Where such a corner lies: across, on the cell's square bent onto the sphere, and up,
// along the sphere's normal there, height at the top.
vec3 cube_point(Cell c, int face, float height, vec3 corner) {
  const vec2 across = (0.5 * gap + (1.0 - gap) * corner.xy) * c.position.w;
  return on_sphere(c.position.xy + across, face) * (1.0 + corner.z * height);
}

// Each cell alive a cube standing on the sphere, as high as it is wide: five sides of two
// triangles each, 30 vertices, as vertex_count counts. A dead cell goes outside clip
// space, so it draws nothing; the sphere's depth hides those on the far side.
void main() {
  const Cell c = pass.cells.at[gl_InstanceIndex];
  const Camera camera = pass.camera.at[0];
  if (c.states.x != alive) {
    normal = vec3(0.0);
    way = vec3(0.0);
    outward = vec3(0.0);
    height = 0.0;
    middle = vec3(0.0);
    light = vec4(0.0);
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    return;
  }

  const int face = int(c.position.z);
  const float tall = distance(cube_point(c, face, 0.0, vec3(0.0, 0.5, 0.0)),
                                cube_point(c, face, 0.0, vec3(1.0, 0.5, 0.0)));
  const int side = gl_VertexIndex / quad_vertices;
  const vec3 corner = side_corner(side, quad_corner(gl_VertexIndex));
  const vec3 at = cube_point(c, face, tall, corner);

  // The side's normal from two of its edges, turned to point out of the cube.
  const vec3 first = cube_point(c, face, tall, side_corner(side, vec2(0.0, 0.0)));
  const vec3 across = cube_point(c, face, tall, side_corner(side, vec2(1.0, 0.0)));
  const vec3 along = cube_point(c, face, tall, side_corner(side, vec2(0.0, 1.0)));
  const vec3 on_side = cube_point(c, face, tall, side_corner(side, vec2(0.5, 0.5)));
  const vec3 inside = cube_point(c, face, tall, vec3(0.5));
  const vec3 crossed = cross(across - first, along - first);

  normal = in_view(dot(crossed, on_side - inside) < 0.0 ? -crossed : crossed, camera);
  way = in_view(at - camera.eye.xyz, camera);
  outward = in_view(inside, camera);
  height = corner.z;
  middle = in_view(-camera.eye.xyz, camera);
  light = pass.light.at[0].color;
  gl_Position = seen(at, camera);
}
