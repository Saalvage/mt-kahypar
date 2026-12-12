#pragma once

#include "../macros.h"

// Calculates (a+delta)^P - a^P with P = MT_KAHYPAR_LX_NORM while avoiding cancellation.
// With b := a + delta, this is delta * (b^(P-1) + b^(P-2) * a + ... + a^(P-1)).
template <typename F>
MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
static F quadratic_delta(F a, F delta) {
	const F b = a + delta;
	F sum = 1;
	F pow_b = 1;
	for (int i = 1; i < MT_KAHYPAR_LX_NORM; ++i) {
		pow_b *= b;
		sum = sum * a + pow_b;
	}
	return delta * sum;
}
