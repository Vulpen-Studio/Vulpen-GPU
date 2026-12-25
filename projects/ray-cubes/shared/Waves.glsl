// The water's waves, for every bounce's trace: sines running their own ways, each a whole
// number of its lengths a loop, so the loop's end meets its start.

const float full_turn = 6.28318530718;
const int wave_count = 8;
// Of each: the way it runs, in radians from x toward z; its length; its share of the
// steepness; and how many of its lengths pass a loop, about as fast as water runs them.
const vec4 waves[wave_count] = vec4[](vec4(0.35, 5.3, 0.20, 2.0),
                                      vec4(1.95, 3.7, 0.18, 3.0),
                                      vec4(5.10, 2.6, 0.16, 3.0),
                                      vec4(3.90, 1.7, 0.14, 4.0),
                                      vec4(0.95, 1.1, 0.12, 5.0),
                                      vec4(2.75, 0.73, 0.09, 6.0),
                                      vec4(5.75, 0.47, 0.07, 8.0),
                                      vec4(1.45, 0.31, 0.04, 10.0));
// How steeply a ray comes down where the waves tilt it half as much: at a grazing look
// they lie down, so few mirrored rays dip back into the water, and far waves, finer than
// a pixel, glitter little.
const float grazing = 0.8;

// The water's normal at a place, for a ray coming down on it so steeply.
vec3 wave_normal(vec2 at, float steep, float phase, float down) {
  vec2 slope = vec2(0.0);
  for (int k = 0; k < wave_count; ++k) {
    const vec4 wave = waves[k];
    const vec2 way = vec2(cos(wave.x), sin(wave.x));
    slope += way * wave.z * cos(full_turn * (dot(way, at) / wave.y - wave.w * phase));
  }
  slope *= steep * down / (down + grazing);
  return normalize(vec3(-slope.x, 1.0, -slope.y));
}
