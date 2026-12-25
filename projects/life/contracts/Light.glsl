// The one light, as lamp writes it, and sphere, cells and sky read it.
struct Light {
  vec4 color; // rgb: how bright it is where it shows whole, white being about 1; w: how
              // high the air round the sphere glows, of the sphere's radius
  vec4 front; // rgb: how bright the sphere is in its middle, less, so its cells stand out
};

VP_READS(Lights, Light);
VP_WRITES(LightsOut, Light);
