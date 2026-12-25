// The camera's frame, for what cells and sphere draw and the sky behind them alike: x
// right, y up the picture, z ahead. A node includes it after contracts/Camera.glsl.

// How far a point one ahead and one aside lies from the picture's middle, across and up,
// the picture square in the middle of any window.
vec2 lens_of(Camera camera) {
  const vec2 size = vec2(frame.resolution);
  return camera.ahead.w * min(size.yx / size, vec2(1.0));
}

// A direction of the world in the camera's frame.
vec3 in_view(vec3 v, Camera camera) {
  return vec3(dot(v, camera.right.xyz), dot(v, camera.up.xyz), dot(v, camera.ahead.xyz));
}

// A point as the camera sees it, its depth counted from the camera's near, as the mesh
// part projects its corners.
vec4 seen(vec3 at, Camera camera) {
  const vec3 view = in_view(at - camera.eye.xyz, camera);
  const vec2 lens = lens_of(camera);
  return vec4(view.x * lens.x, -view.y * lens.y, view.z - camera.right.w, view.z);
}

// The way in the world from the eye through a pixel of the window, as seen puts it there.
vec3 way_through(vec2 pixel, Camera camera) {
  const vec2 aside = (2.0 * pixel / vec2(frame.resolution) - 1.0) / lens_of(camera);
  return normalize(camera.ahead.xyz + aside.x * camera.right.xyz -
                   aside.y * camera.up.xyz);
}
