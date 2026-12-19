// The cube whose six faces of face_side * face_side cells life wraps round its sphere,
// one table for the engine, which steps each cell among its neighbours, cells, which
// draws it where it lies, and sphere, which draws the ground they stand on, so they never
// disagree on a face. A cell's index is face * face_side * face_side + y * face_side + x.

// Each face's outward normal and the ways its x and y go, seen from outside: x right, y
// down, as the camera, up -y, shows the face toward it.
const int cube_faces = 6;
const ivec3 face_normal[cube_faces] = ivec3[](
    ivec3(1, 0, 0), ivec3(-1, 0, 0), ivec3(0, 1, 0),
    ivec3(0, -1, 0), ivec3(0, 0, 1), ivec3(0, 0, -1));
const ivec3 face_x[cube_faces] = ivec3[](
    ivec3(0, 0, 1), ivec3(0, 0, -1), ivec3(1, 0, 0),
    ivec3(1, 0, 0), ivec3(-1, 0, 0), ivec3(1, 0, 0));
const ivec3 face_y[cube_faces] = ivec3[](
    ivec3(0, 1, 0), ivec3(0, 1, 0), ivec3(0, 0, 1),
    ivec3(0, 0, -1), ivec3(0, 1, 0), ivec3(0, 1, 0));

// A point of a cube's face, -1 to 1 across it, on the unit sphere. Each step across the
// face turns the same angle as seen from the middle, an eighth of a turn from its middle
// to an edge, so a cell near an edge comes out about as large as one in the middle,
// where straight lines from the cube would shrink it to a third of the area.
vec3 on_sphere(vec2 at, int face) {
  const float eighth_turn = 0.25 * 3.14159265358979;
  const vec2 even = tan(eighth_turn * at);
  return normalize(vec3(face_normal[face]) + even.x * vec3(face_x[face]) +
                   even.y * vec3(face_y[face]));
}

// GLSL's dot takes floats only; whole numbers keep the fold below exact.
int dot_whole(ivec3 a, ivec3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

// The cell a step of offset from a cell, or -1 where none lies: past a corner of the
// cube, where three faces meet, a cell has seven neighbours, not eight. On the cube
// scaled to span -face_side to face_side, every cell's middle lies at odd steps, so in
// whole numbers a step past an edge folds over it exactly: what went too far is taken off
// along the face's own normal, onto the next face's edge cell.
int cube_neighbour(uint index, ivec2 offset, uint face_side) {
  const int side = int(face_side);
  const int face = int(index) / (side * side);
  const ivec2 cell = ivec2(int(index) % side, int(index) / side % side) + offset;
  const ivec2 along = 2 * cell + 1 - side;
  ivec3 at = side * face_normal[face] + along.x * face_x[face] + along.y * face_y[face];
  const ivec3 over = max(abs(at) - side, 0);
  at = clamp(at, -side, side) - (over.x + over.y + over.z) * face_normal[face];
  const ivec3 on_face = ivec3(equal(abs(at), ivec3(side)));
  if (on_face.x + on_face.y + on_face.z != 1) {
    return -1; // folded over two edges at once: the corner, where no cell lies
  }
  for (int next = 0; next < cube_faces; ++next) {
    if (dot_whole(at, face_normal[next]) == side) {
      const int x = (dot_whole(at, face_x[next]) + side - 1) / 2;
      const int y = (dot_whole(at, face_y[next]) + side - 1) / 2;
      return (next * side + y) * side + x;
    }
  }
  return -1;
}
