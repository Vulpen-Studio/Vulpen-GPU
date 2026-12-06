// The pass block both of the previews' shaders include, so the loader finds the same
// block in each.
#include "baseclasses/GpuLayout.glsl"
#include "contracts/Preview.glsl"

layout(set = 1, binding = 0) uniform Pass {
  Previews previews; // a connection: what shows where, an instance each
} pass;

// "The light of the body is the eye: if therefore thine eye be single, thy whole body
// shall be full of light." Matthew 6:22
