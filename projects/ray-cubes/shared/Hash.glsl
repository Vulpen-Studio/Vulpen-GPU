// A number from 0 to 1 for a whole number and a salt, by integer steps alone, so every
// GPU gives the same (PCG's output step).
float hash(uint value, uint salt) {
  uint h = value * 747796405u + salt * 2891336453u + 1u;
  h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
  h = (h >> 22u) ^ h;
  return float(h) / 4294967295.0;
}
