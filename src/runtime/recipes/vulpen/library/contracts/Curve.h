// A wire from one point to another, in pixels from the window's top left, and the palette
// role it is drawn in, along a cubic whose handles its writer gives, so it leaves and
// arrives as the writer needs: a connection leaves its writer heading right and reaches
// its reader from the left, and turns in a lane as tight as the lane is wide.
// Connections and relations are both curves, so one part draws every line the graph
// shows. One file for both languages (baseclasses/Both.h): C++ writes this struct and the
// curves' shaders read it, 40 bytes a Curve, which the loader holds them to (RA03).
//
// "Looking unto Jesus the author and finisher of our faith; who for the joy that was set
// before him endured the cross, despising the shame, and is set down at the right hand of
// the throne of God." Hebrews 12:2
#ifndef CONTRACTS_CURVE_H
#define CONTRACTS_CURVE_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

struct Curve {
  vec2 from;   // where it leaves
  vec2 to;     // where it arrives
  vec2 leave;  // its first handle, from from: the way it leaves, and how far it holds it
  vec2 arrive; // its second handle, back from to: the way it arrives
  uint role;   // as contracts/Palette.h names the roles
  uint spare;  // nothing: a shader steps a list of them by 40 bytes, which this fills
};

VP_READS(Curves, Curve);

VP_BOTH_END

#endif
