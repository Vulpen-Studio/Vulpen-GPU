// The look every scene here shares: small dots of one ramp of colors, mixed by a pattern,
// in a loop with no seam. A scene includes it after its pass block, whose core to ink,
// colors, seed, frames_per_loop, hold and canvas it reads, and defines picture().
#include "shared/Noise.glsl"

layout(local_size_x = 64) in;

// The color at a place: p in rows of a picture 180 high, x from the middle and y down, at
// the dot it is, for the pattern, and phase how far through the loop, 0 to 1.
vec3 picture(vec2 p, ivec2 at, float phase);

const float rows = 180.0;
const float half_width = 160.0; // of a picture 16 by 9
const float turn = 6.28318530718;

// Each thing drawn takes its own noise from the one seed.
uint salted(uint thing) {
  return pass.seed * 256u + thing * 8u;
}

// 4 by 4 thresholds, spread so any share of them lies even (Bayer's).
const float thresholds[16] = float[](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0,
                                     3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);

// The ramp's color for a tone, from 0, light, to 1, ink.
vec3 ramp(float tone, ivec2 at) {
  const vec3 stops[6] =
      vec3[](pass.core, pass.amber, pass.ember, pass.violet, pass.night, pass.ink);
  const float last = float(max(pass.colors, 2u) - 1u);
  const float threshold = (thresholds[(at.y & 3) * 4 + (at.x & 3)] + 0.5) / 16.0;
  const float step_of = min(floor(clamp(tone, 0.0, 1.0) * last + threshold), last);
  const float along = step_of / last * 5.0;
  const int from = min(int(along), 4);
  return mix(stops[from], stops[from + 1], along - float(from));
}

// Noise that changes through the loop and comes back: its place goes round a circle.
float living(vec2 p, float round_trip, float phase, uint salt) {
  return noise(p + round_trip * vec2(cos(turn * phase), sin(turn * phase)), salt);
}

// Clouds, or mist: two drifts half a loop apart, each strongest while the other starts.
float drifting(vec2 p, vec2 size, float drift, float phase, uint salt) {
  float sum = 0.0;
  for (int i = 0; i < 2; ++i) {
    const float t = fract(phase + 0.5 * float(i));
    const vec2 place = vec2((p.x - drift * t) / size.x + 40.0 * float(i), p.y / size.y);
    sum += (1.0 - abs(2.0 * t - 1.0)) * rough(place, salt);
  }
  return sum;
}

float star(vec2 p, float chance, float phase, uint salt) {
  const ivec2 cell = ivec2(floor(p));
  if (hash(cell, salt) >= chance)
    return 0.0;
  const float own = hash(cell, salt + 1u);
  return 0.55 + 0.35 * sin(turn * ((1.0 + floor(own * 3.0)) * phase + own * 7.0));
}

// What falls: one thing a cell, or none, falls cells a loop, so it ends where it began.
// xy is how far this place is from it, in dots, and z its own number, or -1 for none.
vec3 fallen(
    vec2 p, vec2 cell, int falls, float sway, float chance, float phase, uint salt) {
  const float y = floor(p.y) - round(float(falls) * cell.y * phase);
  const ivec2 id = ivec2(int(floor(p.x / cell.x)), int(floor(y / cell.y)));
  const ivec2 one = ivec2(id.x, id.y - falls * int(floor(float(id.y) / float(falls))));
  const float own = hash(one, salt);
  if (own >= chance)
    return vec3(0.0, 0.0, -1.0);
  const float swing = sway * sin(turn * (2.0 * phase + own * 9.0));
  const vec2 within = vec2(floor(p.x) - float(id.x) * cell.x, y - float(id.y) * cell.y);
  const vec2 spot =
      floor(vec2(hash(one, salt + 1u) * (cell.x - 2.0 * sway - 2.0) + sway + swing,
                 hash(one, salt + 2u) * (cell.y - 2.0)));
  return vec3(within - spot, own / chance);
}

// Whether a pine stands over a place, up rows above the ground: one a cell of a row.
bool pine(float x, float up, float spacing, float tall, uint salt) {
  const float cell = floor(x / spacing);
  for (float at = cell - 1.0; at <= cell + 1.0; ++at) {
    const float own = hash(ivec2(int(at), 0), salt);
    const float middle = floor((at + 0.25 + 0.5 * own) * spacing) + 0.5;
    const float height = tall * (0.45 + 0.55 * hash(ivec2(int(at), 1), salt));
    const float left = 1.0 - up / height;
    if (left <= 0.0)
      continue;
    const float tier = max(height / 9.0, 2.0);
    const float bough = 0.45 + 0.75 * (1.0 - fract(up / tier));
    if (abs(x - middle) < max(0.22 * height * left * bough, 0.6))
      return true;
  }
  return false;
}

// Still water below shore: xy the place it mirrors, z a glint, -1, or a trough, 1, and w
// how near the viewer it is, 0 to 1.
vec4 water(vec2 p, float shore, float rough_by, float phase, uint salt) {
  const float down = p.y - shore;
  const float near = down / (rows - shore);
  const float away = 60.0 / (down + 5.0);
  const float sway = sin(turn * (away * 1.7 + 3.0 * phase)) +
                     0.6 * sin(turn * (away * 3.9 - 5.0 * phase) + p.x * 0.05);
  const float high = 1.0 + floor(3.0 * near);
  const int row = int(floor(down / high)) + int(high) * 256;
  const float wide = 5.0 + 26.0 * near;
  const float shift = wide * hash(ivec2(row, 0), salt);
  const ivec2 cell = ivec2(int(floor((p.x + shift) / wide)), row);
  const float blinks = 2.0 + floor(hash(cell, salt + 2u) * 3.0);
  const float swell = sin(turn * (blinks * phase + hash(cell, salt + 1u)));
  const float within = abs(fract((p.x + shift) / wide) - 0.5) * 2.0;
  const float glint = within < swell - 0.35 ? -1.0 : within < -swell - 0.35 ? 1.0 : 0.0;
  return vec4(
      p.x + round(rough_by * sway * (0.6 + 3.2 * near)), shore - down * 1.1, glint, near);
}

void main() {
  float phase = 0.0;
  if (pass.frames_per_loop > 0u) {
    const uint into = frame.index % pass.frames_per_loop;
    phase = float(into - into % max(pass.hold, 1u)) / float(pass.frames_per_loop);
  }
  const ivec2 size = image_size(pass.canvas);
  const uint invocations = gl_NumWorkGroups.x * gl_WorkGroupSize.x;
  for (uint i = gl_GlobalInvocationID.x; i < uint(size.x * size.y); i += invocations) {
    const ivec2 at = ivec2(i % uint(size.x), i / uint(size.x));
    const vec2 p =
        (vec2(at) + 0.5 - vec2(0.5 * float(size.x), 0.0)) * rows / float(size.y);
    store(pass.canvas, at, vec4(picture(p, at, phase), 1.0));
  }
}
