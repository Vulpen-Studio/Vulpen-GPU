// How far through its loop a node is, from 0 to 1, for lamp, water and spin, whose
// motions each take whole turns a loop, so its end meets its start. Counted from the
// frame index, so it never drifts; 0 frames a loop holds it at its start.
const float turn = 6.28318530718; // radians in a whole turn

float loop_phase(uint frames_per_loop) {
  return frames_per_loop == 0u
             ? 0.0
             : float(frame.index % frames_per_loop) / float(frames_per_loop);
}
