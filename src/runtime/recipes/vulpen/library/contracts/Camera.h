// The camera as the camera part writes it and a shader reads it: where the rays start
// and the frame they spread across, as ray-cubes' rays cast them, or the mesh part
// projects its corners. One file for both languages (baseclasses/Both.h), four vec4s, so
// C++ and the shader lay it out alike, which the loader holds them to (RA03).
//
// "For we have not followed cunningly devised fables, when we made known unto you the
// power and coming of our Lord Jesus Christ, but were eyewitnesses of his majesty."
// 2 Peter 1:16
#ifndef CONTRACTS_CAMERA_H
#define CONTRACTS_CAMERA_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

struct Camera {
  vec4 eye;   // xyz: where every ray starts
  vec4 ahead; // xyz: toward the picture's middle, unit; w: the lens, how far the picture
              // is from the eye for a half height of 1, so the longer, the narrower
  vec4 right; // xyz: across the picture, unit; w: near, where a draw's depth counts from
  vec4 up;    // xyz: up the picture, unit; w: far, where it counts to
};

VP_READS(Cameras, Camera);

VP_BOTH_END

#endif
