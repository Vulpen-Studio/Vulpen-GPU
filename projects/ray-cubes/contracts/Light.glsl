// The one light, as lamp writes it: a ball that shines, which every trace, shadow and
// shade node reads.
struct Light {
  vec4 ball;  // xyz: its middle; w: its radius
  vec4 color; // rgb: how bright it is to look at, past 1 as white is
};

VP_READS(Lights, Light);
VP_WRITES(LightsOut, Light);
