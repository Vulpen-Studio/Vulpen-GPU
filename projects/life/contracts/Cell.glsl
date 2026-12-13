// A cell of the grid as seed-cells sows it, the engine steps it and cells draws it:
// Generations' Cell, without its goods, its terrain and its time.
struct Cell {
  vec4 position; // xy: its square's top left on its face of the cube, which spans -1 to
                 // 1, as shared/Cube.glsl lays the faces out; z: the face; w: its size
  vec4 color;
  ivec4 states; // x: alive or dead
};

const int alive = 1;
const int dead = -1;

VP_READS(Cells, Cell);
VP_WRITES(CellsOut, Cell);
