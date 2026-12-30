// Numbers from 0 to 1 by integer steps alone, so every GPU draws the same picture (PCG's
// output step), and the smooth noise made from them.
uint scramble(uint value) {
  uint h = value * 747796405u + 2891336453u;
  h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
  return (h >> 22u) ^ h;
}

float hash(ivec2 cell, uint salt) {
  return float(scramble(scramble(scramble(salt) + uint(cell.x)) + uint(cell.y))) /
         4294967295.0;
}

float noise(vec2 p, uint salt) {
  const ivec2 cell = ivec2(floor(p));
  const vec2 t = smoothstep(0.0, 1.0, fract(p));
  return mix(mix(hash(cell, salt), hash(cell + ivec2(1, 0), salt), t.x),
             mix(hash(cell + ivec2(0, 1), salt), hash(cell + ivec2(1, 1), salt), t.x),
             t.y);
}

// Four octaves, each half as wide and as strong as the one before.
float rough(vec2 p, uint salt) {
  float sum = 0.0;
  float share = 0.5;
  for (uint octave = 0u; octave < 4u; ++octave) {
    sum += share * noise(p, salt + octave);
    share *= 0.5;
    p *= 2.0;
  }
  return sum / 0.9375; // what the four shares add to
}
