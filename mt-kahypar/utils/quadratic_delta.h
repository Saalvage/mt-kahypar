#pragma once

#include "../macros.h"

// Calculates (a+delta)^P - a^P with P = MT_KAHYPAR_LX_NORM while avoiding cancellation.
template <typename F>
MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
static F quadratic_delta(F a, F delta) {
	const F b = a + delta;
	F sum = 1;
	F b_pow = b;
	for (int i = 1; i < MT_KAHYPAR_LX_NORM; ++i) {
		sum = sum * a + b_pow;
		b_pow *= b;
	}
	return sum * delta;
}
