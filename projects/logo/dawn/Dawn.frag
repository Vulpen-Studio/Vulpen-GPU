#include "baseclasses/GpuLayout.glsl"

// Every field a param of the node; view.vlp says what each does.
layout(set = 1, binding = 0) uniform Pass {
  vec3 core;
  vec3 amber;
  vec3 ember;
  vec3 violet;
  vec3 night;
  float reach;
  vec3 letter;
  vec3 shadow;
  vec3 rim;
  vec3 ground;
  uint dots;
  uint bands;
  float drop;
  float disc;
  float high;
  float inward;
  float breath;
  uint frames_per_loop;
} pass;

layout(location = 0) out vec4 pixel;

// Places are on the disc, its radius 1 and its middle 0, y down.
const vec2 lamp = vec2(0.0, 0.42); // low, at the V's foot
const float turn = 6.28318530718;  // radians in a whole turn
const float tiny = 1.0e-6;         // so a rim of no reach divides by no zero (GLSL02)
const float rim_white = 0.55;      // how nearly white the core's color is in the rim
const int samples = 4;             // a side, of each pixel, for the letter's edges

// The V: two arms of one width, meeting in a flat foot, its top, its foot and its outer
// corners on the dots' edges where 32 lie across the disc, before it stands drop dots
// lower.
const float v_top = -0.5;
const float v_foot = 0.5;
const float v_outer = 0.5625; // the arms' outer edge at the top, from the middle
const float v_outer_foot = 0.125;
const float v_inner = 0.27;  // their inner edge at the top
const float v_notch = 0.165; // where the inner edges meet

// 4 by 4 thresholds, spread so any share of them lies even (Bayer's).
const float thresholds[16] = float[](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0,
                                     3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);

// How far the lamp has swelled, counted from the frame index, so a loop's end meets its
// start.
float swell() {
  const uint frames = pass.frames_per_loop;
  const float phase = frames == 0u ? 0.0 : float(frame.index % frames) / float(frames);
  return 1.0 + pass.breath * (0.5 - 0.5 * cos(turn * phase));
}

// The rim's light: outside, life's glow (its shared/Light.glsl) for a disc seen from far
// away; inside, the same fall over a reach of its own, so the two meet at the edge.
float glow(float r) {
  const float reach = r > 1.0 ? pass.high : pass.inward;
  const float share = reach / max(reach + abs(r - 1.0), tiny);
  return share * share;
}

// Light over light, as a screen shows them: it never passes white.
vec3 over(vec3 under, vec3 light) {
  return 1.0 - (1.0 - under) * (1.0 - light);
}

// The light's color at a place from 0, the core, to 1, the night, by a cubic B-spline:
// the colors run into each other with no ring where one is.
vec3 along(float place) {
  const vec3 stops[5] =
      vec3[](pass.core, pass.amber, pass.ember, pass.violet, pass.night);
  const int last = stops.length() - 1;
  const float at = clamp(place, 0.0, 1.0) * float(last);
  const int from = min(int(at), last - 1);
  const float t = at - float(from);
  return (stops[max(from - 1, 0)] * (1.0 - t) * (1.0 - t) * (1.0 - t) +
          stops[from] * (3.0 * t * t * t - 6.0 * t * t + 4.0) +
          stops[from + 1] * (-3.0 * t * t * t + 3.0 * t * t + 3.0 * t + 1.0) +
          stops[min(from + 2, last)] * t * t * t) /
         6.0;
}

// The lamp's light in steps of color, each dot taking the nearer or the farther one by
// its threshold.
vec3 sky(vec2 p, float dot_size, float light) {
  const ivec2 at = ivec2(floor(p / dot_size));
  const vec2 middle = (vec2(at) + 0.5) * dot_size;
  const float place = distance(middle, lamp) / (pass.reach * light);
  const float threshold = (thresholds[(at.y & 3) * 4 + (at.x & 3)] + 0.5) / 16.0;
  const float bands = float(max(pass.bands, 1u));
  return along(floor(place * bands + threshold) / bands);
}

bool in_v(vec2 p) {
  const float down = (p.y - v_top) / (v_foot - v_top);
  const float notch = (p.y - v_top) / (v_notch - v_top);
  return p.y > v_top && p.y < v_foot && abs(p.x) < mix(v_outer, v_outer_foot, down) &&
         abs(p.x) > v_inner * (1.0 - notch);
}

// The V and its shadow, a dot down and to the right, over what is behind them, each by
// the share of the pixel it covers.
vec3 lettered(vec3 behind, vec2 p, float pixel_size, float dot_size) {
  vec3 sum = vec3(0.0);
  for (int i = 0; i < samples * samples; ++i) {
    const vec2 within = (vec2(i % samples, i / samples) + 0.5) / float(samples) - 0.5;
    const vec2 at = p + within * pixel_size - vec2(0.0, pass.drop * dot_size);
    sum += in_v(at) ? pass.letter : in_v(at - dot_size) ? pass.shadow : behind;
  }
  return sum / float(samples * samples);
}

// The window takes linear light; the colors here are as a screen shows them.
vec3 linear(vec3 c) {
  const vec3 curved = pow((c + 0.055) / 1.055, vec3(2.4));
  return mix(c / 12.92, curved, greaterThan(c, vec3(0.04045)));
}

void main() {
  const vec2 window = vec2(frame.resolution);
  const float radius = 0.5 * pass.disc * min(window.x, window.y); // in pixels
  const vec2 p = (gl_FragCoord.xy - 0.5 * window) / radius;
  const float dot_size = 2.0 / float(max(pass.dots, 1u));
  const float r = length(p);
  const float light = swell();

  const vec3 rim_foot = mix(pass.core, vec3(1.0), rim_white);
  const vec3 rim = mix(pass.rim, rim_foot, smoothstep(-0.8, 0.6, p.y));
  const vec3 air = min(rim * glow(r) * light, vec3(1.0));
  const float inside = clamp((1.0 - r) * radius + 0.5, 0.0, 1.0);
  const vec3 lit = over(sky(p, dot_size, light), air);
  const vec3 face = lettered(lit, p, 1.0 / radius, dot_size);
  pixel = vec4(linear(mix(over(pass.ground, air), face, inside)), 1.0);
}
