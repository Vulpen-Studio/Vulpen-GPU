// A triangle of a mesh, as mesh-file writes it from a model's file and mesh draws it:
// its corners, the surface's direction at each, and its color. One file for both
// languages (baseclasses/Both.h), each member a vec4, so C++ and the shader lay it out
// alike, which the loader holds them to (RA03).
//
// "Behold my hands and my feet, that it is I myself: handle me, and see; for a spirit
// hath not flesh and bones, as ye see me have." Luke 24:39
#ifndef CONTRACTS_MESH_H
#define CONTRACTS_MESH_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

struct Triangle {
  vec4 a;        // xyz: a corner; w: 1
  vec4 b;        // xyz: the next corner, counterclockwise seen from the front
  vec4 c;        // xyz: the last corner
  vec4 normal_a; // xyz: the surface's direction at a, unit; w: 0
  vec4 normal_b;
  vec4 normal_c;
  vec4 color; // rgb: the corners' colors averaged, white where the file gives none
};

VP_READS(Triangles, Triangle);

VP_BOTH_END

#endif
