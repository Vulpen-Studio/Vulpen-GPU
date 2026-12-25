// How light leaves a face, and what a ray leaving the scene sees, for shade, reflect and
// sky alike, so what a face mirrors and what it shows of its own add up to what met it.

const vec3 horizon = vec3(0.10, 0.040, 0.032);
const vec3 zenith = vec3(0.0025, 0.008, 0.030);
const vec3 below = vec3(0.002, 0.005, 0.012);
const float band = 0.045;        // how high the horizon's light reaches, as a sine
const float grazing_power = 5.0; // Schlick's

// Schlick's: how much a face mirrors of each color, from how much it mirrors head on and
// the cosine between its normal and the way back along the ray; all of it at a grazing
// angle, whatever its color.
vec3 fresnel(vec3 head_on, float cosine) {
  return head_on + (1.0 - head_on) * pow(1.0 - clamp(cosine, 0.0, 1.0), grazing_power);
}

// What a ray sees once it leaves the scene: the last of the day low over the water,
// night above it, dark below.
vec3 sky(vec3 direction) {
  return mix(direction.y >= 0.0 ? zenith : below, horizon, exp(-abs(direction.y) / band));
}
