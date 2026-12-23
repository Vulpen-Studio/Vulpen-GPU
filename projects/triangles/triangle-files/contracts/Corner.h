// A corner of the triangle as the face draws it: where it is in clip space, y pointing
// down, and its color, which the rasterizer blends across the face toward the others'.
// One file for both languages: corners/Corners.cpp writes Corners and face/Face.vert
// reads them from this struct, so the two cannot drift apart (C02).
#ifndef CONTRACTS_CORNER_H
#define CONTRACTS_CORNER_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

struct Corner {
  vec4 position;
  vec4 color;
};

VP_READS(Corners, Corner);

VP_BOTH_END

#endif
