// The one light the sphere and its cells are lit by, Phong's, so the two never disagree
// on where it stands: each vertex shader hands on toward_light, and each fragment shader
// lights its surface by phong.

// Toward the light in the camera's frame: x right, y up the picture, z toward the eye, so
// the light keeps to the picture's upper left however a drag turns the sphere.
const vec3 light_seen = vec3(-0.5, 0.6, 0.6);
// How lit a side the light misses is, so the sphere's far side still shows its cells.
const float ambient = 0.15;

// The light's direction in the world, from the camera's axes.
vec3 toward_light(vec3 right, vec3 up, vec3 ahead) {
  return light_seen.x * right + light_seen.y * up - light_seen.z * ahead;
}

// v at unit length; none for none, where normalize is undefined (GLSL02).
vec3 unit(vec3 v) {
  const float l = length(v);
  return l > 0.0 ? v / l : vec3(0.0);
}

// A surface of color lit: ambient, then diffuse by how squarely it faces the light, then
// a highlight of strength specular where the light glances off it toward the eye, the
// tighter the higher shininess.
vec3 phong(vec3 color, vec3 normal, vec3 to_eye, vec3 to_light, float specular,
           float shininess) {
  const vec3 n = unit(normal);
  const vec3 l = unit(to_light);
  const float diffuse = max(dot(n, l), 0.0);
  const float glance = max(dot(reflect(-l, n), unit(to_eye)), 0.0);
  const float highlight = diffuse > 0.0 ? pow(glance, shininess) : 0.0;
  return color * (ambient + (1.0 - ambient) * diffuse) + specular * highlight;
}
