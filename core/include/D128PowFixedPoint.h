// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128POWFIXEDPOINT_H
#define DECIMAL128C_CORE_D128POWFIXEDPOINT_H

// pow(x, y) = e^(y ln x) in fixed point, decimal128-c-libbid's method: ln x in 256-bit
// fixed point, times y, then e^u to 34 digits with an error below 2^-42 of a unit in
// the last place. That error decides the rounding of nearly every result.

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "Round.h"

// x^y for a finite x > 0 other than 1 and a finite nonzero y that is not an integer.
// True, with the correctly rounded result in *out, when the fixed-point value decides
// the rounding. False, with no result and no flags, when it does not: an exact result
// (which takes the preferred exponent), one within the error of half way between two
// decimal128 values, a result near or beyond the ends of the range, or |y ln x| below
// 10^-36. The caller computes those another way.
bool d128_powFixedPoint(D128 x, D128 y, Round rounding, Context *ctxnull, D128 *out);

#endif
