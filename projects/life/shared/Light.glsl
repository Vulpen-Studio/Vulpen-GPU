// How the sphere's light shows, for the sphere, its cells and the sky alike.

const float exposure = 1.4; // ray-cubes' tone's, so the two look alike
const float tiny = 1.0e-6;  // so an air of no height divides by no zero (GLSL02)

// v at unit length; none for none, where normalize is undefined (GLSL02).
vec3 unit(vec3 v) {
  const float l = length(v);
  return l > 0.0 ? v / l : vec3(0.0);
}

// The share of the light that the air round the sphere turns toward the eye, along a way
// from it, for a sphere of radius 1 with its middle there: all of it along the sphere's
// edge, where the way through the air is longest, and less the farther past the edge it
// goes, within the air's height, or the more squarely it meets the sphere.
float glow(vec3 way, vec3 middle, float high) {
  const float along = dot(middle, unit(way));
  const float aside = sqrt(max(dot(middle, middle) - along * along, 0.0));
  const float off_edge = aside > 1.0 ? aside - 1.0 : sqrt(1.0 - aside * aside);
  const float share = high / max(high + off_edge, tiny);
  return share * share;
}

// Light as the window shows it, its brightest squeezed in below 1.
vec4 shown(vec3 light) {
  return vec4(1.0 - exp(-exposure * light), 1.0);
}
