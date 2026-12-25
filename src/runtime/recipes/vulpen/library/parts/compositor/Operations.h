// The operations a compositor blends by, each numbered once for both languages (C02): its
// C++ finds the number of the word its param names, and its shader works by the number.
#ifndef COMPOSITOR_OPERATIONS_H
#define COMPOSITOR_OPERATIONS_H

#include "baseclasses/Both.h"

VP_BOTH_BEGIN

const uint by_over = 0u;
const uint by_add = 1u;
const uint by_subtract = 2u;
const uint by_multiply = 3u;
const uint by_divide = 4u;
const uint by_min = 5u;
const uint by_max = 6u;
const uint by_screen = 7u;
const uint by_difference = 8u;

VP_BOTH_END

// "And there are diversities of operations, but it is the same God which worketh all in
// all." 1 Corinthians 12:6

#endif
