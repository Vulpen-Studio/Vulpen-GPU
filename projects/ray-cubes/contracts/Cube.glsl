// A cube as rings lays it out and spin moves it, which place turns into an Instance.
struct Cube {
  vec4 center; // xyz: its middle; w: half its side
  vec4 turn;   // x: its heading, in radians; yz: how far it leans about x and about z
  vec4 color;  // rgb: its color; a: how much of what meets it, head on, it mirrors
  vec4 motion; // x: its quarter turns a loop; y: how high it bobs; z: how far it leans;
               // w: where in its bob it starts, from 0 to 1
};

VP_READS(Cubes, Cube);
VP_WRITES(CubesOut, Cube);
