// The water, as water writes it and every trace reads it: flat, at height 0, out to the
// horizon, its waves only tilting what it mirrors.
struct Water {
  vec4 color; // rgb: its body's color; a: how much it mirrors, head on
  vec4 waves; // x: how steep they are; y: how far through their loop, from 0 to 1
};

VP_READS(Waters, Water);
VP_WRITES(WatersOut, Water);
