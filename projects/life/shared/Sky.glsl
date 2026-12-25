// The sky round the sphere, ray-cubes' own, its horizon redder and brighter, as no water
// mirrors it here: the last of the day along the middle of the picture, night above it,
// dark below. sky draws it, and the cells mirror its night. It keeps to the picture
// however a drag turns the sphere, so directions are the camera's, y up.

const vec3 horizon = vec3(0.28, 0.082, 0.043);
const vec3 zenith = vec3(0.0025, 0.008, 0.030);
const vec3 below = vec3(0.002, 0.005, 0.012);
const float band = 0.045; // how high the horizon's light reaches, as a sine

// The sky without the day's last light, as a cube's top mirrors it: the horizon lies
// behind the sphere, so a top shows none of it, and stays dark all over the sphere.
vec3 night(vec3 direction) {
  return mix(below, zenith, smoothstep(-band, band, direction.y));
}

vec3 sky(vec3 direction) {
  return mix(night(direction), horizon, exp(-abs(direction.y) / band));
}
