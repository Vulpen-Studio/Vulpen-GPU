// What both's C++ writes and its shader sums, written once for the two languages.
#ifndef MISTAKES_PAIR_H
#define MISTAKES_PAIR_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

struct Pair {
  vec2 at;
  float size;
  uint sides;
};

VP_READS(Pairs, Pair);

// A float then a vec3: 16 bytes as C++ lays them out, 32 as GLSL does, so the loader
// must refuse it, though the text is one.
struct Skewed {
  float size;
  vec3 lean;
};

VP_READS(Skews, Skewed);

// As large as a Pair and another struct: the loader must refuse it at a Pair's port.
struct Other {
  vec4 all;
};

VP_READS(Others, Other);

VP_BOTH_END

#endif
