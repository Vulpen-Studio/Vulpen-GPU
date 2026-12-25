// The lamp's ball as a ray meets it, for trace, and as the mist around it glows, for
// shade.

// How far along the ray it meets the ball; negative when it meets it nowhere ahead.
float ball_hit(vec4 ball, vec3 origin, vec3 direction) {
  const vec3 offset = origin - ball.xyz;
  const float along = dot(offset, direction);
  const float inside = along * along - dot(offset, offset) + ball.w * ball.w;
  return inside < 0.0 ? -1.0 : -along - sqrt(inside);
}

// The share of the ball's light that mist along a ray, as far as given, turns toward the
// eye: at each point the share of the view the ball fills there, summed over the ray in
// one step, as that sum is an arc tangent; and less the farther aside the ray passes, as
// mist turns light a little far more than a lot, so the glow hugs the ball.
float misted(vec4 ball, vec3 origin, vec3 direction, float far) {
  const vec3 toward = ball.xyz - origin;
  const float along = dot(toward, direction);
  const float aside = max(sqrt(max(dot(toward, toward) - along * along, 0.0)), ball.w);
  const float share = ball.w / aside;
  return share * share * ball.w * (atan((far - along) / aside) + atan(along / aside));
}
