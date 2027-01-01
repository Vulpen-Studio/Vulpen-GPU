#pragma once

#include "runtime/Operator.h"

// What nodes cost together, in milliseconds a frame, smoothed and as the last frame took
// it: whether any of them cooks or has a pass, and whether a pass of theirs went untimed;
// the barriers placed before their passes;
// and why one of them is left out, one failing before one that only waits for the live
// build, or with none left out, what one warns of, so the graph's box shows it. probe
// stats and the graph's heat sum them alike, so both tell the same cost.
namespace {

// "Take heed therefore unto yourselves, and to all the flock, over the which the Holy
// Ghost hath made you overseers, to feed the church of God, which he hath purchased with
// his own blood." Acts 20:28

struct Weight {
  float cpu = 0.0f;
  float cpu_last = 0.0f;
  float gpu = 0.0f;
  float gpu_last = 0.0f;
  bool cooks = false;
  bool runs = false;
  bool untimed = false;
  std::uint32_t barriers = 0;
  std::string_view problem; // as its bind's first error names it; empty for none
  bool waits = false;
  bool warns = false;
  bool left_out = false; // a node view show left out is among them
  // What a table's rows of the files it shows sum to, in the column shown, and how many.
  float listed = 0.0f;
  std::uint32_t rows = 0;
  // The first and the last step of the frame their passes run in, as the graph counts
  // them; 0 for none known.
  std::uint32_t step = 0;
  std::uint32_t last_step = 0;
};

// How much a problem says, so a box holding several nodes tells the most: an error, then
// a warning, which asks something of a person, then a wait, which ends on its own.
int weight_of(std::string_view problem, bool waits, bool warns) {
  return problem.empty() ? 0 : waits ? 1 : warns ? 2 : 3;
}

// A node's time counts on the CPU while it cooks and on the GPU while its pass was timed;
// one view show left out costs nothing, whatever it cost before.
void add(Weight &weight, const VP::Cost &cost) {
  if (cost.cooks && !cost.left_out) {
    weight.cpu += cost.cpu;
    weight.cpu_last += cost.cpu_last;
  }
  if (cost.timed && !cost.left_out) {
    weight.gpu += cost.gpu;
    weight.gpu_last += cost.gpu_last;
  }
  const bool runs = cost.runs && !cost.left_out;
  weight.cooks = weight.cooks || (cost.cooks && !cost.left_out);
  weight.runs = weight.runs || runs;
  weight.untimed = weight.untimed || (runs && !cost.timed);
  weight.barriers += cost.left_out ? 0 : cost.barriers;
  weight.left_out = weight.left_out || cost.left_out;
  if (weight_of(cost.problem, cost.waits, cost.warns) >
      weight_of(weight.problem, weight.waits, weight.warns)) {
    weight.problem = cost.problem;
    weight.waits = cost.waits;
    weight.warns = cost.warns;
  }
}

} // namespace
