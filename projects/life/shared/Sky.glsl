// The sky round the sphere, ray-cubes' own: the last of the day along the middle of the
// picture, night above it, dark below. sky draws it, and the cells mirror it. It keeps to
// the picture however a drag turns the sphere, so directions are the camera's, y up.

const vec3 horizon = vec3(0.10, 0.040, 0.032);
const vec3 zenith = vec3(0.0025, 0.008, 0.030);
const vec3 below = vec3(0.002, 0.005, 0.012);
const float band = 0.045; // how high the horizon's light reaches, as a sine

vec3 sky(vec3 direction) {
  return mix(direction.y >= 0.0 ? zenith : below, horizon, exp(-abs(direction.y) / band));
}
